#!/usr/bin/env python3
"""Resolve Pi KMS/HDMI ALSA names at boot; do not assume DRM card0."""
import argparse
from pathlib import Path
import re
import time


def detect(sysroot=Path('/sys'), procroot=Path('/proc')):
    connectors = sorted((sysroot / 'class/drm').glob('card*-HDMI-A-*'))
    connected, available = [], []
    for connector in connectors:
        match = re.fullmatch(r'(card\d+)-HDMI-A-\d+', connector.name)
        if not match:
            continue
        try:
            status = (connector / 'status').read_text().strip()
        except OSError:
            continue
        available.append('/dev/dri/' + match[1])
        if status == 'connected':
            connected.append(available[-1])
    drm = (connected or available or [None])[0]
    audio = None
    for card in sorted((procroot / 'asound').glob('card[0-9]*')):
        try:
            name = (card / 'id').read_text().strip()
        except OSError:
            continue
        if re.fullmatch(r'vc4hdmi\d*', name, re.I):
            audio = f'plughw:CARD={name},DEV=0'
            break
    return drm, audio


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    deadline = time.monotonic() + 20
    while True:
        drm, audio = detect()
        if drm and audio:
            break
        if time.monotonic() >= deadline:
            raise SystemExit('Pi KMS / vc4 HDMI audio unavailable; check boot config and reboot')
        time.sleep(0.25)
    # Detection is limited to controlled device/card identifiers, never shell input.
    args.output.write_text(f'SYSDVR_DRM_DEVICE={drm}\nSYSDVR_AUDIO_DEVICE={audio}\nSYSDVR_LED_PATH=none\n'
                          f'SYSDVR_OPTS="--decoder v4l2 --drm={drm} --audio-device {audio}"\n')


if __name__ == '__main__':
    main()
