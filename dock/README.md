# sysdvr-lite 2.1.2 dock manager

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
The manager holds an unprivileged-in-DRM-terms file descriptor (master released)
to prevent last-close display restoration, plus tty graphics state. It does not
claim USB, process frames or play audio. It queries worker health once per ten seconds and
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

Installation and updates use the root `install.sh` / `update.sh` entry points.
The shared internal `dock/deploy.sh BUILD_DIR` deploys the coordinator after
both clients are built and tested. The old development-only installer was removed.

It installs only the new clients/manager under `/opt/sysdvr-dock-2.0.0`,
plus three new systemd units. It disables the old unit's independent boot
symlink so the manager can select it without a startup race. Its unit and SysDVR runtime source are unchanged; ordinary installation can
rebuild the same legacy pipeline. Existing options are preserved. The coordinator is enabled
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

USB/HDMI replug, worker watchdog recovery, boot startup and Frame Tap HOME/game
transitions were tested on hardware. A physical SysDVR selection test in the
combined manager remains deferred. Isolation tests protect its runtime/build
inputs, original tests, unit and console module; deployment and user docs evolve.

CLOSEFB preserves active scanout across worker exits. Identical HDMI modes use a
vblank flip rather than a new modeset. The manager seeds fbdev with the waiting
panel and keeps DRM alive without owning master. All these operations are outside
the steady video path; no extra frame queue is added. Older kernels without
CLOSEFB fall back to RMFB and may show a brief transition.

Release coverage: only Switch firmware **22.5.0** was tested. Menu/game handoffs
can pause briefly; after a Switch reboot, Ultrahand may need one open/close cycle before capture works normally. See
[known issues](../docs/KNOWN-ISSUES.md) and [latest measurements](../docs/AUDIO-VALIDATION.md).

## 2.1.1 maintenance release

The dock adds stricter decoder/DRM checks, independent audio recovery, NV12 framebuffer caching, on-demand GPU initialization, stage timing and transactional deployment. The reference-preserving two-slot queue remains; drop/IDR and transition-snapshot experiments are excluded. Short black game/menu transitions and rare audio underruns remain documented. Kernel and console binaries are unchanged. [Release validation](../docs/VALIDATION-2.1.1.md).

## 2.1.2 installer update (unreleased)

Installer and updater accept `--install-kernel` to fetch the pinned exp3 archive
with mandatory SHA256 verification and existing platform/boot rollback checks.
`--kernel-bundle PATH` retains offline installation. Reboot and confirmation
remain manual. The ordinary update preserves kernel and renderer settings.
Video/audio runtime and the stable Switch payload are unchanged from 2.1.1;
the unsuccessful Ultrahand experiment is excluded.
