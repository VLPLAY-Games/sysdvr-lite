# sysdvr-lite 2.0.0

[Русский](README.ru.md) · [Changelog](CHANGELOG.md)

A USB-to-HDMI streaming dock for Nintendo Switch / Switch Lite, built for the **Orange Pi Zero 2W (Allwinner H618)** with Armbian / Debian 13 arm64. No desktop, PC viewer or capture card is needed during use.

Version 2.0.0 adds **Switch Frame Tap** alongside the existing SysDVR 1.3.1 video/audio pipeline. The dock detects the connected USB protocol and runs one client at a time. The SysDVR decoder, audio processing, tests and Switch module are retained.

| | SysDVR | Frame Tap USB Dock |
|---|---|---|
| Game video | 720p30 | 720p30 / 720p60 / 1080p30 |
| HOME / system windows | Waiting screen | Native 720p, capture cap 60 FPS |
| Switch software | SysDVR; optional project screen-watchdog patch | Frame Tap v0.7.23; project USB-only module/app/overlay for all features |
| Network streaming | Not used | Removed from the project's Switch build |

Frame Tap profiles are **capture limits**, not resolution or FPS overrides for a game. Native 1080p requires a game that renders 1080p, with Docked selected using ReverseNX-RT. The dock does not raise Switch clocks or change the game's rendering mode. HOME remains 720p. A game running at 30 FPS will not produce 60 unique game frames.

Only one USB streaming module may own the Switch USB interface at boot: **enable either SysDVR or Frame Tap**, not both. The dock's automatic selection does not switch modules on the console.

## Hardware and software

- Orange Pi Zero 2W with Armbian / Debian 13 arm64, a working mainline Cedrus decoder and Panfrost GPU driver. Tested kernel: 6.18.
- Stable power, an HDMI display and a USB data connection to the Switch. This is a streaming dock, not a replacement for Nintendo's charging / USB-PD dock hardware.
- A Switch with compatible Atmosphère custom firmware. Project Frame Tap testing used firmware 22.5.0.
- Default **CMA: 128 MiB**. The installer configures this; reboot if it changes. A measured 1080p30 run retained about 65 MiB free CMA.

For the board enclosure I use [this Printables case](https://www.printables.com/model/650329-orange-pi-zero-2w-case) simply as a protective board cover. Numerous tests of our own models kept revealing shortcomings; those models are no longer included.

## Install on the board

From a checkout of this version:

```sh
sudo ./install.sh --language en
```

The script installs dependencies, builds both backends, configures CMA, preserves existing audio options, and enables `sysdvr-dock.service`. The SysDVR unit remains installed but loses its independent boot startup; the coordinator starts it when a SysDVR console is detected. Frame Tap and waiting workers are started on demand.

After this version reaches `main`, the same installer is available through:

```sh
curl -fsSL https://raw.githubusercontent.com/VLPLAY-Games/sysdvr-lite/main/install.sh | sudo bash -s -- --language en
```

`--yes` accepts noninteractive installation. `--no-cma` leaves boot memory settings untouched. `--video-mode 1920x1080` can configure a boot HDMI mode if needed. Existing SysDVR-specific CLI options retain their previous meaning; Frame Tap currently uses hardware Cedrus + GPU conversion and the HDMI ALSA device `plughw:CARD=HDMI,DEV=0`.

`--binary` uses the **complete 2.0.0 Debian 13 arm64 archive**, including both dock clients, once it is published on the release page. An old 1.x binary archive is rejected instead of silently installing an incomplete dock. Source installation does not need a published binary.

## Install on the Switch

For SysDVR, see the [console module instructions](switch-module/README.md).

For Frame Tap, use the project's USB-only Switch package with the Frame Tap v0.7.23 launcher/donor. Its files are:

```text
atmosphere/contents/0100000000000C20/exefs.nsp
atmosphere/contents/0100000000000C21/...
switch/switch-frame-tap/switch-frame-tap.nro
switch/.overlays/switch-frame-tap.ovl
```

Back up the existing module and config before replacing them, disable the competing USB module's `flags/boot2.flag`, and reboot Atmosphère. [Build and patch instructions](frame-tap/switch/README.md) and [profile/configuration details](frame-tap/switch/USB-ONLY-PROFILES.md) are included. Upstream stock v0.7.23 USB streaming is also supported; the project's profiles, improved HOME transitions and player-selection audio require the patched build.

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

## Operation and troubleshooting

- Connect the console over USB; image and audio return automatically. USB / HDMI disconnection shows a static waiting screen. Workers recover through systemd/watchdogs.
- Waiting text uses native-size antialiased English or Russian glyphs. The framebuffer is redrawn on state changes, not continuously.
- HDMI EDID is checked for stereo LPCM audio support. A warning appears when support is absent/unknown or the output is unavailable. EDID support may mean speakers **or a headphone output**, not necessarily built-in speakers.
- Slow green LED: waiting. Solid green: video. Fast green: CPU at least 80 °C, until it cools to at most 76 °C.

```sh
systemctl status sysdvr-dock sysdvr-dock-frametap sysdvr-dock-waiting sysdvr-lite
journalctl -u sysdvr-dock -u sysdvr-dock-frametap -u sysdvr-dock-waiting -u sysdvr-lite -f
cat /opt/sysdvr-dock-2.0.0/VERSION    # 2.0.0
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

On the test board, Frame Tap 720p30 / 1080p30 measured about **15.1 / 18.1 ms** from complete video packet arrival on the dock to KMS vblank, with about **5.1 / 6.7% of one CPU core** used. These are individual minute-long runs, **not Switch-to-display or input-to-photon latency guarantees**. HDMI output was 1080p60; the saved SysDVR 1.3.1 baseline used 720p60, so its 18.3 ms result is not a controlled direct comparison.

USB replug, HDMI replug, watchdog recovery, boot startup, HOME60 → game1080p30 → HOME60, screen-off behavior and waiting-screen handoffs were tested on hardware. A fresh physical SysDVR auto-selection test in the combined manager remains deferred; its runtime code and original tests are unchanged. Fast host-client restarts may require automatic retries before the Frame Tap stream resynchronizes. Witcher 3 pre-menu audio, loading narration and gameplay audio were validated with AM DVR patches disabled. Persona recording-blocked sections and compatibility with every title/system applet still need validation.

[Architecture and services](dock/README.md) · [Frame Tap receiver](frame-tap/README.md) · [Legacy SysDVR reference](docs/legacy/README-1.3.1.md)

GPL-2.0; see [LICENSE](LICENSE). Switch Frame Tap patches retain upstream license/notice requirements.
