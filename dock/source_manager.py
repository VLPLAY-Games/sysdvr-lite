#!/usr/bin/env python3
"""Select one systemd-owned display client. Never opens USB, DRM or ALSA."""
import argparse
import fcntl
import errno
import os
import struct
import logging
from pathlib import Path
import signal
import socket
import subprocess
import threading
import time

UNITS = {
    "sysdvr": "sysdvr-lite.service",
    "frame-tap": "sysdvr-dock-frametap.service",
    "waiting": "sysdvr-dock-waiting.service",
}
USB_IDS = {(0x18D1, 0x4EE0): "sysdvr", (0x1209, 0x5F1E): "frame-tap"}


class Hotplug:
    """Receive kernel notifications; a periodic scan covers missed events."""
    def __init__(self):
        self.socket = None
        try:
            self.socket = socket.socket(socket.AF_NETLINK, socket.SOCK_DGRAM, 15)
            self.socket.bind((0, 1))  # NETLINK_KOBJECT_UEVENT, kernel multicast
            self.socket.setblocking(False)
        except OSError as error:
            logging.warning("hotplug events unavailable, using polling: %s", error)
            self.close()

    def changed(self):
        changed = False
        if self.socket:
            for _ in range(64):
                try:
                    data = self.socket.recv(8192)
                except BlockingIOError:
                    break
                except OSError:
                    self.close()
                    break
                changed |= b"SUBSYSTEM=usb\0" in data or b"SUBSYSTEM=drm\0" in data
        return changed

    def close(self):
        if self.socket:
            self.socket.close()
            self.socket = None


def detect_sources(root):
    found = set()
    for device in (root / "bus/usb/devices").glob("*"):
        try:
            pair = tuple(int((device / key).read_text().strip(), 16)
                         for key in ("idVendor", "idProduct"))
        except (OSError, ValueError):
            continue
        if pair in USB_IDS:
            found.add(USB_IDS[pair])
    return found


def display_connected(root):
    for status in (root / "class/drm").glob("card*-HDMI-A-*/status"):
        try:
            if status.read_text().strip() == "connected":
                return True
        except OSError:
            pass
    return False


def choose_source(sources, display, current):
    if not display:
        return "waiting"  # headless idle still owns the thermal/status LED
    # If two consoles are present, retain the current one; otherwise SysDVR
    # has a deterministic priority. Never run both display clients.
    if current in sources:
        return current
    for source in ("sysdvr", "frame-tap"):
        if source in sources:
            return source
    return "waiting"


class Debounce:
    def __init__(self, seconds=0.75):
        self.seconds = seconds
        self.candidate = object()
        self.since = 0.0

    def ready(self, desired, now):
        if desired != self.candidate:
            self.candidate, self.since = desired, now
        return now - self.since >= self.seconds


class Systemd:
    def __init__(self, executable="/usr/bin/systemctl"):
        self.executable = executable

    def call(self, *args):
        result = subprocess.run([self.executable, *args], capture_output=True,
                                text=True, timeout=25, check=False)
        if result.returncode:
            raise RuntimeError(f"systemctl {' '.join(args)}: {result.stderr.strip()}")
        return result.stdout

    def transition(self, target):
        # A blocking stop finishes DRM/ALSA cleanup before the next start.
        self.call("stop", *UNITS.values())
        if target:
            self.call("reset-failed", UNITS[target])
            self.call("start", UNITS[target])

    def state(self, source):
        return self.call("show", "--property=ActiveState", "--value", UNITS[source]).strip()


def run(root, systemd, stop, hotplug=None):
    current = None
    initialized = False
    debounce = Debounce()
    retry_at = 0.0
    backoff = 1.0
    health_at = 0.0
    scan_at = 0.0
    sources, display = set(), False
    try:
        while not stop.is_set():
            now = time.monotonic()
            changed = hotplug.changed() if hotplug else False
            if changed or now >= scan_at:
                sources, display = detect_sources(root), display_connected(root)
                scan_at = now + (5 if hotplug and hotplug.socket else 1)
            desired = choose_source(sources, display, current)
            recover = False
            if initialized and current and desired == current and now >= health_at:
                health_at = now + 10
                try:
                    recover = systemd.state(current) in ("failed", "inactive")
                except (RuntimeError, subprocess.TimeoutExpired, OSError) as error:
                    logging.warning("worker state unavailable: %s", error)
            if (recover or not initialized or desired != current) and debounce.ready(desired, now) and now >= retry_at:
                try:
                    systemd.transition(desired)
                except (RuntimeError, subprocess.TimeoutExpired, OSError) as error:
                    logging.error("source handoff failed: %s", error)
                    retry_at = now + backoff
                    backoff = min(backoff * 2, 15)
                else:
                    logging.info("source: %s -> %s", current or "none", desired or "no HDMI display")
                    current, initialized = desired, True
                    health_at = now + 10
                    backoff = 1.0
            stop.wait(0.25)
    finally:
        systemd.call("stop", *UNITS.values())


class DisplayLifetime:
    """Keep DRM open across workers without owning master or scanout resources."""
    def __init__(self):
        self.fd = None
        try:
            self.fd = os.open(os.environ.get("SYSDVR_DRM_DEVICE", "/dev/dri/card0"), os.O_RDWR | os.O_CLOEXEC)
            try:
                fcntl.ioctl(self.fd, 0x641F, 0)  # DRM_IOCTL_DROP_MASTER
            except OSError as error:
                if error.errno != errno.EINVAL:  # already not master
                    raise
            logging.info("display lifetime held without DRM master")
        except OSError as error:
            logging.warning("display lifetime unavailable: %s", error)
            self.close()

    def close(self):
        if self.fd is not None:
            os.close(self.fd)
            self.fd = None


class ConsoleGuard:
    """Keep fbcon out of DRM worker handoffs; restore its original mode on exit."""
    def __init__(self):
        self.fd = None
        try:
            self.fd = os.open("/dev/tty1", os.O_RDWR | os.O_NOCTTY)
            mode = bytearray(4)
            fcntl.ioctl(self.fd, 0x4B3B, mode)  # KDGETMODE
            self.mode = struct.unpack("i", mode)[0]
            fcntl.ioctl(self.fd, 0x4B3A, 1)  # KDSETMODE / KD_GRAPHICS
        except OSError as error:
            logging.warning("console handoff guard unavailable: %s", error)
            if self.fd is not None:
                os.close(self.fd)
                self.fd = None

    def close(self):
        if self.fd is not None:
            try:
                fcntl.ioctl(self.fd, 0x4B3A, self.mode)
            finally:
                os.close(self.fd)
                self.fd = None


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sysfs-root", type=Path, default=Path("/sys"))
    args = parser.parse_args()
    logging.basicConfig(level=logging.INFO, format="%(message)s")
    stop = threading.Event()
    for number in (signal.SIGINT, signal.SIGTERM):
        signal.signal(number, lambda *_: stop.set())
    hotplug = Hotplug()
    console = ConsoleGuard()
    if console.fd is not None:
        try:
            subprocess.run(["/opt/sysdvr-dock-2.0.0/bin/dock-waiting", "--console-background"],
                           timeout=5, check=True)
        except (OSError, subprocess.SubprocessError) as error:
            logging.warning("console background unavailable: %s", error)
    display_lifetime = DisplayLifetime()
    try:
        run(args.sysfs_root, Systemd(), stop, hotplug)
    finally:
        hotplug.close()
        display_lifetime.close()
        console.close()


if __name__ == "__main__":
    main()
