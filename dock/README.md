# Experimental 2.0.0 dock manager

The released SysDVR 1.3.1 source, binary, unit and configuration are retained.
The new manager chooses one systemd-owned display client from USB sysfs IDs:

| USB ID | Worker |
| --- | --- |
| 18d1:4ee0 | Existing `sysdvr-lite.service` |
| 1209:5f1e | New `sysdvr-dock-frametap.service` |
| Neither, HDMI connected | Static `sysdvr-dock-waiting.service` |
| HDMI disconnected | Headless waiting worker (status/thermal LED, no stream) |

Detection uses kernel USB/DRM hotplug notifications and read-only sysfs, with
a 750 ms stable-state requirement. A five-second control scan covers missed
events (one-second polling if netlink is unavailable). If both protocols are present, retain the active one; initially
prefer SysDVR. Stop all workers synchronously before starting the chosen one.
No shell interpolation, USB probing/claiming, frame processing or audio work
occurs in the manager. It queries worker health once per ten seconds and
recovers a failed/inactive worker. Failed handoffs have bounded retry backoff.

Frame Tap uses `--continuous`, not a test timer. It exits on a USB error or
15 seconds without any stream/status packets, allowing systemd to restart it.
Its USB reader notifies a 20-second systemd watchdog at most once per second;
stalled decoding eventually blocks that reader and stops watchdog progress.
The existing SysDVR unit keeps its original watchdog and options unchanged.
Frame Tap's video thread draws a localized static waiting panel after a
1.5-second video pause, then replaces it with resumed video. The common idle
screen never decodes video or opens ALSA and redraws only on state changes.
The existing language setting and HDMI audio support/warnings are reused.

Build on the board:

```
cmake -S dock -B build/frame-tap -DCMAKE_BUILD_TYPE=Release
cmake --build build/frame-tap -j4
ctest --test-dir build/frame-tap --output-on-failure
```

Development installation (not yet integrated into the public installer):

```
sudo sh dock/install-dev.sh build/frame-tap
```

It installs only the new clients/manager under `/opt/sysdvr-dock-2.0.0`,
plus three new systemd units. It disables the old unit's independent boot
symlink so the manager can select it without a startup race. Its actual unit,
binary, options and SysDVR pipeline are unchanged. The coordinator is enabled
at boot; worker units are started on demand. Normal stop/restart of the
coordinator stops its workers. External manual starts of a display client
while this manager is running are unsupported.

Rollback to the original standalone service:

```
sudo systemctl disable --now sysdvr-dock.service
sudo systemctl enable --now sysdvr-lite.service
```

Inspect state and logs:

```
systemctl status sysdvr-dock sysdvr-dock-frametap sysdvr-dock-waiting sysdvr-lite
journalctl -u sysdvr-dock -u sysdvr-dock-frametap -u sysdvr-dock-waiting
```

USB replug, HDMI replug, worker recovery, boot persistence and real SysDVR
selection require physical-board tests. A synthetic USB-ID test proves
selection logic, not reception of a real SysDVR stream. No latency or
universal compatibility guarantee follows from a successful build.
