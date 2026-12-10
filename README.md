# sysdvr-lite 2.1.2 (unreleased)

> **2.1.2 development:** optional kernel download/install through `--install-kernel` in installer/updater. Tested source and binary deployment on Orange Pi; video/audio runtime and the stable Switch payload remain unchanged. [Validation](docs/VALIDATION-2.1.2.md).

> **2.1.1:** refreshed waiting screen, stricter video validation, independent audio recovery, cached NV12 framebuffers, on-demand GPU initialization and transactional update rollback. The short black game/menu transition remains; buffer sizes, kernel and Switch binaries are unchanged. [Validation and limits](docs/VALIDATION-2.1.1.md).

> **2.1.0:** optional direct NV12 output on Orange Pi Zero 2W, with the validated H618 exp3 kernel. Processing averaged **6.15 ms** versus about **13.40 ms** with GPU conversion (~54% less). The default stock-kernel GPU path stays available. Uneven cadence and rare audio underruns remain known limitations; these are dock-side timings, not end-to-end latency. [Latest report](docs/VALIDATION-2026-12-08.md).

> Switch package: **Frame Tap v0.7.26 + one USB-dock integration patch**. Its tested console binaries are unchanged from the 2026-12-04 package refresh. Only Switch Lite / HOS **22.5.0** has been checked.


[Русский](README.ru.md) · [Changelog](CHANGELOG.md)

A USB-to-HDMI streaming dock for Nintendo Switch / Switch Lite, built for the **Orange Pi Zero 2W (Allwinner H618)** with Armbian / Debian 13 arm64. No desktop, PC viewer or capture card is needed during use.

Version 2.0.0 adds **Switch Frame Tap** alongside the existing SysDVR 1.3.1 video/audio pipeline. The dock detects the connected USB protocol and runs one client at a time. The SysDVR decoder, audio processing, tests and Switch module are retained.

| | SysDVR | Frame Tap USB Dock |
|---|---|---|
| Game video | 720p30 | 720p30 / 720p60 / 1080p30 |
| HOME / system windows | Waiting screen | Native 720p, capture cap 60 FPS |
| Switch software | SysDVR; optional project screen-watchdog patch | Frame Tap v0.7.26; project USB-only module/app/overlay for all features |
| Network streaming | Not used | Removed from the project's Switch build |

Frame Tap profiles are **capture limits**, not resolution or FPS overrides for a game. Native 1080p requires a game that renders 1080p, with Docked selected using ReverseNX-RT. The dock does not raise Switch clocks or change the game's rendering mode. HOME remains 720p. A game running at 30 FPS will not produce 60 unique game frames.

Only one USB streaming module may own the Switch USB interface at boot: **enable either SysDVR or Frame Tap**, not both. The dock's automatic selection does not switch modules on the console.

**Display fix in 2.1.0:** removed the thin green bottom line seen with cropped 1080p NV12 buffers. GPU texture sampling is clamped to the visible image instead of padded rows.

## Platforms

| Board | Status | Installation |
| --- | --- | --- |
| **Orange Pi Zero 2W (Allwinner H618)** | **Primary platform**; the standard installer and release dock binaries target this board | Instructions below |
| **Raspberry Pi Zero 2 W (BCM2710A1)** | **Experimental support**, maintained in a separate branch; not included in the standard release binaries | [Pi branch and instructions](https://github.com/VLPLAY-Games/sysdvr-lite/tree/feature/rpi-zero-2w/platforms/rpi-zero-2w) |

Orange Pi remains the recommended board for this project. Initial Raspberry Pi
hardware tests confirmed Frame Tap 720p30 and 1080p30 video/audio, but measured
substantially higher dock-side latency than the Orange Pi runs. The latest clean
Pi 1080p30 test measured about **68 ms average** from packet arrival to KMS vblank;
this excludes Switch capture/encoding and monitor processing, and is not a
controlled comparison between boards. Frame pacing, sustained stability,
reconnects and SysDVR on Pi still need further validation. See the Pi instructions
for current results and limitations; use its separate installer for that board.

The H618 kernel bundle must never be installed on a Raspberry Pi.

## Hardware and software

- Orange Pi Zero 2W with Armbian / Debian 13 arm64, a working mainline Cedrus decoder and Panfrost GPU driver. Tested kernel: 6.18.
- Stable power, an HDMI display and a USB data connection to the Switch. This is a streaming dock, not a replacement for Nintendo's charging / USB-PD dock hardware.
- A Switch with compatible Atmosphère custom firmware. This project build has been tested **only on firmware 22.5.0**. Other firmware versions are unverified.
- Default **CMA: 128 MiB**. The installer configures this; reboot if it changes. A measured 1080p30 run retained about 65 MiB free CMA.

For the board enclosure I use [this Printables case](https://www.printables.com/model/650329-orange-pi-zero-2w-case) simply as a protective board cover. Numerous tests of our own models kept revealing shortcomings; those models are no longer included.

## Install on the board

From a checkout of this version:

```sh
sudo ./install.sh --language en
```

The script installs dependencies, builds both backends, configures CMA, preserves existing audio options, and enables `sysdvr-dock.service`. The SysDVR unit remains installed but loses its independent boot startup; the coordinator starts it when a SysDVR console is detected. Frame Tap and waiting workers are started on demand.

Install directly from `main`:

```sh
curl -fsSL https://raw.githubusercontent.com/VLPLAY-Games/sysdvr-lite/main/install.sh | sudo bash -s -- --language en
```

`--yes` accepts noninteractive installation. `--no-cma` leaves boot memory settings untouched. `--video-mode 1920x1080` can configure a boot HDMI mode if needed. Existing SysDVR-specific CLI options retain their previous meaning; Frame Tap uses hardware Cedrus with GPU conversion or optional direct NV12 and the HDMI ALSA device `plughw:CARD=HDMI,DEV=0`.

`--binary` uses the **complete 2.1.1 Debian 13 arm64 archive**, including both dock clients, attached to the release. An old 1.x binary archive is rejected instead of silently installing an incomplete dock. Source installation does not need a published binary.

## Install on the Switch

For SysDVR, see the [console module instructions](switch-module/README.md).

For Frame Tap, download **FrameTap-USB-Dock-2.1.1-Switch.zip** from [release 2.1.1](https://github.com/VLPLAY-Games/sysdvr-lite/releases/tag/v2.1.1). It includes the project's USB-only module/app/overlay and the matching launcher/donor, built from **v0.7.26 + one consolidated integration patch**. Its files are:

```text
atmosphere/contents/0100000000000C20/exefs.nsp
atmosphere/contents/0100000000000C21/...
switch/switch-frame-tap/switch-frame-tap.nro
switch/.overlays/switch-frame-tap.ovl
```

Back up the existing module and config before replacing them, disable the competing USB module's `flags/boot2.flag`, and reboot Atmosphère. [Build and patch instructions](frame-tap/switch/README.md) and [profile/configuration details](frame-tap/switch/USB-ONLY-PROFILES.md) are included. Upstream stock USB streaming is also supported; the project's profiles, improved HOME transitions and player-selection audio require the patched build.

Select a game profile in the Frame Tap manager or the Tesla/Ultrahand overlay's **Stream profile** row. HOME uses a separate 60 FPS limit. “Screen off while streaming” keeps the console display off across HOME/game transitions and restores it after USB disconnect.

## Update and language

From the installed source checkout:

```sh
sudo ./update.sh
sudo ./update.sh --no-pull        # install this local checkout
sudo ./update.sh --language ru    # settings only; no download or rebuild
sudo ./update.sh --language en
```

Updates preserve CMA and `/etc/default/sysdvr-lite`, including the selected language. A binary installation keeps using complete release binaries; `--build` returns to source builds. Language-only changes restart the coordinator, never start a competing SysDVR worker alongside Frame Tap.

The board updater does not replace Switch SD files. Update the console package separately and reboot when its module changes.

## Optional direct NV12 / kernel update

For automatic download of the validated kernel, use `sudo ./install.sh --install-kernel --direct-nv12` or `sudo ./update.sh --install-kernel --direct-nv12`. The kernel is pinned to the tested exp3 release, with a mandatory SHA256 check. `--install-kernel` alone preserves the video preference. Reboot manually, then confirm using the command below; no automatic reboot or confirmation is performed.

GPU conversion remains the default on a new installation. To enable the tested direct path, download `sysdvr-lite-opi-zero2w-nv12-kernel-6.18.57-exp3.tar.gz` and its `.sha256` from [2.1.0](https://github.com/VLPLAY-Games/sysdvr-lite/releases/tag/v2.1.0), verify with `sha256sum -c`, then:

```sh
sudo ./update.sh --no-pull --build --kernel-bundle /absolute/path/sysdvr-lite-opi-zero2w-nv12-kernel-6.18.57-exp3.tar.gz --direct-nv12
sudo reboot
# After checking SSH, picture and HDMI sound, within five minutes of boot:
sudo python3 /var/lib/sysdvr-kernel/install-kernel.py confirm
```

Installation is restricted to the tested Armbian Orange Pi Zero 2W / 6.18.57 baseline. It retains stock files and DTB, creates a versioned initramfs, and saves the previous boot selection. Without confirmation, a userspace timer restores that selection and reboots. **A kernel failing before systemd still needs physical microSD recovery.** This is not a universal Armbian kernel upgrade. [Requirements, rollback and commands](docs/INSTALL-UPDATE-2.1.0.md).

`sudo ./update.sh --gpu` returns to GPU rendering; `--direct-nv12` requests NV12 on an already supported kernel. Unsupported capabilities fall back to GPU. Ordinary updates preserve the saved renderer and do not install a kernel. The internal `/opt/sysdvr-dock-2.0.0` service path is retained for compatibility; its VERSION file now says 2.1.2.

To upgrade from **2.0.0 or 1.3.1**, fetch the new scripts first, then run them (replace the checkout path if needed):

```sh
cd /opt/sysdvr-lite
sudo -u "$(stat -c %U .)" git pull --ff-only origin main
sudo ./update.sh --no-pull
```

Fetching first avoids continuing inside the old updater after its pull. Settings, language and CMA are preserved. Updating the Switch is separate; an already refreshed v0.7.26 console package needs no binary update for 2.1.1. Disable readonly-root and reboot before updating if applicable.

## Operation and troubleshooting

- Connect the console over USB; image and audio return automatically. USB / HDMI disconnection shows a static waiting screen. Workers recover through systemd/watchdogs.
- Waiting text uses native-size antialiased English or Russian glyphs. The framebuffer is redrawn on state changes, not continuously.
- HDMI EDID is checked for stereo LPCM audio support. A warning appears when support is absent/unknown or the output is unavailable. EDID support may mean speakers **or a headphone output**, not necessarily built-in speakers.
- Slow green LED: waiting. Solid green: video. Fast green: CPU at least 80 °C, until it cools to at most 76 °C.

```sh
systemctl status sysdvr-dock sysdvr-dock-frametap sysdvr-dock-waiting sysdvr-lite
journalctl -u sysdvr-dock -u sysdvr-dock-frametap -u sysdvr-dock-waiting -u sysdvr-lite -f
cat /opt/sysdvr-dock-2.0.0/VERSION    # 2.1.2
grep Cma /proc/meminfo
```

The frozen SysDVR executable still reports `1.3.1` with `--version`; the overall dock version is in `/opt/sysdvr-dock-2.0.0/VERSION`.

Do not manually start display workers while the coordinator is active. To return to standalone SysDVR:

```sh
sudo systemctl disable --now sysdvr-dock.service
sudo systemctl enable --now sysdvr-lite.service
```

The Switch must also have SysDVR enabled for this rollback to stream. Existing readonly-root deployments must disable the overlay and reboot before updates; see [the helper](tools/readonly-root.sh).

## Validation and limits

**2.1.1:** see the [release validation report](docs/VALIDATION-2.1.1.md) for the final build, control measurements and remaining limits. Rejected transition and queue-dropping experiments are excluded.

**2.1.0, 1080p30 final minute:** 6.152 ms average / 6.562 ms p95 processing; 16.229 ms average / 17.707 ms p95 arrival-to-vblank. Zero video/audio errors in the measured minute; six long display intervals, and one audio underrun later in normal service. No buffer increase. [Full report](docs/VALIDATION-2026-12-08.md). The following earlier measurements use a different pipeline/scene and are historical.


The latest clean-module minute-long Witcher 3 test at **720p30** measured **19.07 ms average / 20.59 ms p95** from a complete video packet on the dock to KMS vblank, about **9.8% of one CPU core**, and at least **77.7 MiB free CMA**. It had no ALSA underruns, audio write errors, queue overflows, client restarts or audio reanchors within the measured minute. [Measurement details and scope](docs/AUDIO-VALIDATION.md).

Earlier separate runs measured about 15.1 ms at 720p30 and 18.1 ms at 1080p30; the saved SysDVR baseline was 18.3 ms with a different HDMI mode. Different scenes, encoders and refresh phases make these descriptive results, not a controlled performance comparison. They exclude Switch capture/encoding, earlier USB transfer and monitor processing.

Tested games: **The Witcher 3** (including loading narration) and **Persona 5 Royal, including the third semester**, with no problems observed in the owner's checks. AM DVR patches were disabled for the Witcher audio retest. USB/HDMI reconnect, watchdog recovery, boot startup, HOME60 ↔ game1080p30, screen-off and waiting handoffs were also tested.

Known limits:

- This project build has been tested **only on Switch firmware 22.5.0**.
- Menu ↔ game transitions can briefly pause the picture and sound.
- After a Switch reboot, the first Ultrahand opening may not appear on HDMI. Open and close it once; subsequent openings work normally for the rest of that boot session (owner observation).
- Fast host-client restarts may need automatic retries to resynchronize. A fresh physical SysDVR auto-selection test in the combined manager remains deferred; its original runtime/tests are preserved.
- These tests do not guarantee every title, system applet, audio layout or firmware. See [known issues](docs/KNOWN-ISSUES.md).

[Architecture and services](dock/README.md) · [Frame Tap receiver](frame-tap/README.md) · [Legacy SysDVR reference](docs/legacy/README-1.3.1.md)

GPL-2.0; see [LICENSE](LICENSE). Switch Frame Tap patches retain upstream license/notice requirements.
