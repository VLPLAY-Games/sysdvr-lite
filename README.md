# sysdvr-lite 2.1.0 — Raspberry Pi Zero 2 W (experimental)

[Русский](README.ru.md) · [Detailed Pi instructions and test history](platforms/rpi-zero-2w/README.md) · [Changelog](CHANGELOG.md)

A USB-to-HDMI streaming dock for Nintendo Switch / Switch Lite on **Raspberry Pi Zero 2 W**. The Pi receives Frame Tap video/audio over USB, decodes H.264 in hardware and outputs through HDMI. No desktop or PC viewer is needed during use.

This branch is experimental. Frame Tap **720p30 and 1080p30** have been tested on hardware. The separate SysDVR backend is included, but its Pi hardware validation remains pending. The coordinator detects the connected protocol and runs one client at a time.

## Requirements

- **Raspberry Pi Zero 2 W** and **Raspberry Pi OS Lite 64-bit**, with the Raspberry Pi kernel/firmware. The original Pi Zero and other boards, including CM0-based devices, are not validated by this installer.
- A microSD card, stable 5 V power supply, mini-HDMI display connection and a **micro-USB OTG host adapter** for the Pi's USB data port. Use the separate power input to power the Pi.
- A USB data cable to a Switch running compatible Atmosphère and a USB streaming module. The project has been checked on Switch firmware **22.5.0** only.
- Internet for initial source/dependency downloads; subsequent local source updates can run offline when dependencies are installed.

Switch charging is not implemented or guaranteed. HDMI audio requires a compatible display/audio output.

## Install

Run on the Pi:

```sh
curl -fsSL https://raw.githubusercontent.com/VLPLAY-Games/sysdvr-lite/feature/rpi-zero-2w/install-rpi.sh | sudo bash -s -- --language en
sudo reboot
```

The installer checks the board and OS, downloads the Pi branch, installs only missing dependencies, builds with one job and runs its tests. First installation configures vc4 KMS, USB host mode, firmware GPU memory and a 128 MiB CMA pool. Reboot after the first installation.

Source files default to `/opt/sysdvr-lite-rpi`; use `--dir /absolute/path` to choose another directory. The dock starts automatically after boot. The HDMI login terminal is disabled so it cannot overwrite the waiting screen; administration remains available over SSH.

The Pi uses the **bcm2835-codec hardware decoder plus GPU conversion**. Direct NV12 scanout is not enabled. Build/deployment failures retain a backup and attempt to restore installed files; this does not protect against power loss during writes.

## Switch setup

Use a compatible USB-mode Frame Tap installation; the project's [2.1.0 Switch package](https://github.com/VLPLAY-Games/sysdvr-lite/releases/tag/v2.1.0) is available separately. Updating the Pi does not replace Switch SD files.

Enable **either Frame Tap or SysDVR**, not both: only one module may own the console's USB interface. For SysDVR, see the [console module instructions](switch-module/README.md); the Pi backend still needs independent hardware validation.

Start with **720p30**, then try **1080p30**. These are capture limits, not game resolution/FPS overrides. The Pi does not overclock the console or change the game's rendering mode. **720p60, HOME60 and 1080p60 are not validated targets for this port.**

## Update and language

Rerun the installation command to download the latest Pi branch and update an existing installation. Ordinary updates preserve boot settings and restart the dock without requiring a reboot.

From an existing checkout or a source archive transferred from a PC:

```sh
sudo bash install-rpi.sh --update --offline
sudo bash install-rpi.sh --update --language ru
```

`--offline` requires all build dependencies to be present. The local installer updates exactly that checkout; it does not fetch newer source. `--language en|ru` selects the interface language during installation/update.

## Status and limits

- Hardware H.264 decoding, GPU conversion, HDMI video/audio, the waiting screen and automatic startup work on the tested Pi. The redundant automatic-source footer has been removed.
- All **six CTest targets** passed on host and Pi on 2026-12-09. These include configuration, installer rollback, protocol, PCM queue, source manager and audio recovery checks.
- After the latest reboot, 1080p30 service windows remained around **30 FPS**. This does not guarantee even frame presentation or low latency.
- The earlier clean 2026-12-05 run averaged about **68 ms** from packet arrival to KMS vblank. A later run after builds/restarts averaged about **118 ms** across complete measurement windows and recorded **five ALSA underruns**. These are different runs, not a controlled comparison or end-to-end latency measurements.
- Audio underruns, uneven frame pacing and intermittent SSH/Wi-Fi loss remain unresolved. CMA free fell below 1 MiB in a post-boot snapshot, so contiguous-memory headroom is a known limitation. No queue/audio buffer increase was made.
- SysDVR on Pi, system transitions, reconnects and long audio/video sessions need more testing. Other hardware models are not validated.

See the [Pi validation record](platforms/rpi-zero-2w/README.md#candidate-validation--2026-12-09) for scope and remaining work.

## Diagnostics and useful tests

```sh
systemctl status sysdvr-rpi-devices sysdvr-dock sysdvr-dock-frametap sysdvr-dock-waiting
journalctl -b -u sysdvr-dock -u sysdvr-dock-frametap -u sysdvr-dock-waiting -f
cat /opt/sysdvr-dock-2.0.0/VERSION
cat /run/sysdvr-rpi.env
grep -E 'MemAvailable|CmaTotal|CmaFree' /proc/meminfo
vcgencmd get_throttled
```

The historical service directory remains `/opt/sysdvr-dock-2.0.0`; its `VERSION` file identifies the installed build. DRM and HDMI audio devices are detected at boot. The Pi ACT LED is left under OS control. Logs may not survive reboot on systems without persistent journaling.

For testing, report your board, OS/kernel, capture profile, picture/audio quality, stuttering, HOME ↔ game transitions and USB reconnect behavior. Do not start competing display workers manually while the coordinator is active.

GPL-2.0; see [LICENSE](LICENSE). Switch Frame Tap retains upstream license/notice requirements.
