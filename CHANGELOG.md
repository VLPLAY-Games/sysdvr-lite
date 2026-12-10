# Changelog

## 2.1.2 (Unreleased)

### Installation
- Add `--install-kernel` to installer/updater: download the pinned, validated exp3 bundle with mandatory archive SHA256 verification, platform preflight and existing boot rollback protection. Manual reboot and post-boot confirmation remain required.
- Keep `--kernel-bundle PATH` for offline installation and reject combining the two options. Preserve the renderer preference unless `--direct-nv12` or `--gpu` is supplied. Ordinary updates do not install a kernel.

### Investigation in progress
- Missing screenshot click and audio in in-game system dialogs; Ultrahand artifacts and reduced HOME frame rate remain open. The first test candidate did not fix Ultrahand and was rolled back; no new Switch payload is included.

## 2.1.1 (2026-12-09)

### Waiting screen
- Remove the redundant automatic-source footer, move the version to the bottom-right corner and show active HDMI resolution/refresh below the audio device.
- Add a red status line when EDID is unavailable or invalid; show `Hardware video decoding + NV12` when direct NV12 is selected. Keep English/Russian layouts and saved renderer settings consistent between workers.

### Reliability and updates
- Preserve scanout ownership after failed GPU modesets/page flips. Validate H.264 bounds and check Cedrus request completion/dequeue errors before continuing.
- Recover HDMI audio independently of video; discard obsolete PCM and fade reopened output without adding samples or increasing the ALSA buffer.
- Stage the frozen SysDVR backend, both dock clients, units and options as one deployment transaction; restore previous files/settings if worker health checks fail.
- Keep the original reference-preserving compressed-video queue. The attempted nonblocking drop/IDR policy was rejected after a real menu-transition recovery loop and is not included.

### NV12 and diagnostics
- Cache framebuffer imports by DMA allocation identity and layout, with bounded capacity, active-scanout leases and invalidation before decoder teardown.
- Defer EGL/GBM/shader initialization while direct NV12 is usable; initialize GPU on demand for fallback/overlays. The first GPU use can pause longer; initialized GPU resources remain available afterward.
- Report the actual submitted renderer and separate host USB, queue, decoder, rendering and vblank timing stages. Support bounded stage traces and legacy trace analysis.

### Validation and known limits
- Host/native arm64 and ASan/UBSan checks cover protocol, parser, request failures, audio recovery, deployment rollback, queue backpressure and cache lifetime. See [2.1.1 validation](docs/VALIDATION-2.1.1.md) for final live results and rejected candidates.
- The short black transition between game and system menu remains. Attempts to hold the previous picture produced artifacts and were excluded. Rare audio underruns and uneven cadence also remain open.
- Kernel, Switch binaries, queue capacities and the 50 ms ALSA buffer are unchanged. Frame Tap console files remain the tested v0.7.26 payload; existing 2.1.0 users need only update the board.

## 2.1.0 (2026-12-08)

### Video and deployment
- Add opt-in H618 direct NV12 scanout with a pinned exp3 kernel and DE33 coefficient SRAM fix; retain GPU fallback and the unchanged SysDVR 1.3.1 backend. Dock processing is about 6.15 ms vs 13.40 ms in same-session GPU controls; this is not end-to-end latency.
- Fix cropped NV12 GPU sampling at the bottom edge. Keep experimental parallel rendering optional; the measured release setup uses the synchronous presenter.
- Add explicit kernel-bundle install/update, matching initramfs generation, preserved stock files/DTB/boot selection, confirmation and userspace rollback. This does not provide pre-userspace bootloader recovery or a generic Armbian migration.
- Stage and transactionally deploy dock clients, validate binary archive paths and preserve renderer settings. Recover audio with a 5 ms in-place fade without inserting samples or enlarging the 50 ms ALSA buffer.
- Add frame/input timing analysis, installer rollback tests and release validation records. Nine host/native CTest targets pass.

### Validation and limits
- Final 60-second 1080p30 run: processing mean 6.152 ms / p95 6.562 ms; arrival-to-vblank mean 16.229 ms / p95 17.707 ms; zero measured video/audio errors, six long presentation intervals. One later audio underrun remains a known issue, as does phase-dependent cadence.
- Only Switch Lite/HOS22.5.0 is checked. Menu/game pauses, first Ultrahand opening after reboot and limited game720p60 coverage remain documented. Raspberry Pi Zero 2 W stays experimental in its separate branch.

### Source maintenance
- Move the current Switch build to pinned upstream v0.7.26 with one integration patch in `frame-tap/switch`; remove the old v0.7.23 patch series and duplicate migration directory. Update CI and source build instructions. Release 2.1.0 carries the tested v0.7.26 console payload from the refreshed 2.0.0 package.

### Fixes
- Restore current HOME focus on late USB/HDMI attach for the opt-in receiver; wake the console display while the receiver is absent and retain screen-off across active handoffs.
- Retain direct game audio interception before a late receiver connection while streaming/audio are enabled. No additional audio buffer is introduced; console-side forwarding overhead remains unmeasured.
- Capture MyPage audio alongside the other system applet audio sources (included in the consolidated Switch integration patch).
- Backport upstream size-only restart optimization: skip the buffer-settle wait when picture size changes within the same buffer generation; retain it for rebuilt buffers (upstream 9cae486; retained on the new base).
- Both changes were tested on Switch Lite, HOS 22.5.0, in the downstream USB build. This does not remove all menu/game transition pauses.


## 2.0.0 (2026-12-02)

### Features
- Add isolated Frame Tap USB reception with Cedrus hardware decoding and GPU/DRM output, alongside the unchanged SysDVR 1.3.1 runtime.
- Automatically select the USB protocol; permanent coordinator, on-demand display workers, watchdog recovery and static localized waiting screens.
- Add USB-only Switch app/module/overlay with 720p30, 720p60 and 1080p30 game profiles; HOME/system UI uses native 720p with a separate 60 FPS capture cap. Remove network transmission, discovery, network settings and online updater from this Switch build. No automatic overclocking.
- Support focus-aware HOME/game transitions and player-selection audio, with explicit menu/game metadata and separate bounded audio policies.
- Keep the Switch backlight off across HOME/game transitions when selected; restore it after USB disconnect.
- Native-size antialiased waiting text and smooth DRM worker handoffs preserve scanout until the next frame.
- Integrate both backends into installation, updates, language changes and complete Debian 13 arm64 binary packages.

### Fixes
- Preserve complete multichannel audio frames and mix concurrent direct audio outputs without concatenating their durations. Include the observed six-channel narration channel in stereo.
- Ignore unused audio-buffer descriptor fields while retaining allocation bounds: uninitialized offsets caused missing narration and intermittent loading audio in The Witcher 3.
- Bound Binder command logging instead of producing a line every frame. Temporary audio investigation counters and raw capture transport are excluded from the normal module.

### Validation and limits
- Hardware-tested USB/HDMI reconnect, boot, watchdog, HOME60/game1080p30 cycles, screen-off and waiting handoffs. Minute-long dock-only latency averages:15.1ms at720p30,18.1ms at1080p30; these exclude Switch capture/encoding and monitor processing. CMA128MiB retained about65MiB free at1080p30.
- Physical SysDVR selection in the combined manager remains deferred; original runtime tests and build inputs are preserved. Rapid Frame Tap client restarts may require automatic synchronization retries. Witcher 3 loading narration, menu and gameplay audio were confirmed clean with AM DVR patches disabled; Persona 5 Royal including the third semester was also checked without observed problems.

- Latest clean-module Witcher 3 720p30 minute: 19.07 ms average / 20.59 ms p95 packet-to-vblank, 9.8% of one core, at least 77.7 MiB free CMA; zero ALSA underruns, audio write errors or queue overflows. Different scenes/refresh phases prevent a controlled comparison with earlier runs.
- This project build was tested only on Switch firmware 22.5.0. Menu/game handoffs can pause briefly; After a Switch reboot, Ultrahand may need one open/close cycle before it appears normally on HDMI. All 19 runtime patches are included; temporary audio investigation instrumentation is excluded.


## 1.3.1 (2026-11-23)

### Fixes
- Keep the game-waiting screen while the Switch restarts its USB streaming session after leaving HOME, instead of briefly showing “Dock ready. Connect your Switch”. A physical disconnect or failed reconnect still shows the console-waiting screen.

### Validation
- Confirmed HOME → game recovery and physical USB disconnect/reconnect on a real Switch. A 60-second hardware run processed 1,800 frames with zero video queue drops, USB/ALSA errors or audio synchronization corrections; average processing was 7.06 ms, CPU use 8.70% of one core.
- Switch module, audio buffers, batching and A/V offset are unchanged from 1.3.0.

## 1.3.0 (2026-11-23)

### Features
- Choose English or Russian during installation (`--language en|ru`). Change the interface language later with `update.sh --language en|ru`, without downloading or rebuilding; ordinary updates preserve the setting. All waiting screens and HDMI warnings use the selected language, with English as the default.
- Replaced the technical text-only waiting banner with a static graphical status screen: a single block in the selected language, plain-language video/audio statuses with green/yellow/red/grey colours, and technical details in the footer. The screen redraws only when its state changes; game-waiting dots are replaced by the same static panel.
- Check the active HDMI display EDID for stereo LPCM at 48 kHz / 16 bit. Distinguish unsupported audio, unknown display capabilities, and an unavailable ALSA output.
- Show a localized warning card at the top right of the video for eight seconds, and keep the warning visible while waiting for the console or game. Recheck on display reconnect and remove the warning when audio becomes available. Disabled with `--no-audio`, for offline replays, and for explicitly selected non-HDMI audio devices.

### Fixes
- USB reads now preserve all logical SysDVR packets, including audio following a video transfer whose size is a multiple of 512 bytes. The old reader discarded trailing packets, causing occasional audio clicks or brief pauses. Partial packets are retained across reads; ALSA buffer size, audio batching and A/V offset are unchanged.
- A/V synchronization no longer treats an unavailable ALSA playback clock as zero delay, or applies a correction to a packet immediately after an audio timestamp discontinuity.
- Wait for the first keyframe before decoding at startup, preventing green frames on the first Switch connection after boot.
- Align the waiting-screen status panel with the heading and indent its video/audio text consistently on both waiting screens.

### Switch module
- Unchanged from 1.2.3. No headphone routing or volume-control changes; HDMI volume remains controlled by the display or connected audio device.

### Tests
- Added EDID parser tests (including damaged and truncated blocks), warning state and timer tests, drawing bounds checks, and language configuration tests.
- Added USB stream regression tests for combined/split packets, all five video sizes observed during the audio investigation, maximum payloads, reconnect greetings and malformed headers; USB tests also run under ASan/UBSan in CI. Added audio clock/discontinuity tests.
- A two-minute hardware test processed 3,600 frames with no video queue drops, ALSA write errors or audio synchronization corrections. Mean packet-to-display-submission processing was 7.08 ms, CPU use 8.76% of one core. A separate 87-second audio capture had no timestamp gaps and identical input/output PCM; the listener reported no defects. These are dock-side measurements, not end-to-end input latency.


## 1.2.3

### Features
- Green board LED: slow blinking while waiting for the Switch, a game, or HDMI; steady while video frames are displayed. CPU temperature at or above 80 °C overrides this with fast blinking until it cools to 76 °C or below.

### Documentation
- Removed the custom 3D dock models after repeated tests continued to reveal shortcomings. The README now links to the Orange Pi Zero 2W Case used simply as a case for the board.

## 1.2.2

### Fixes
- The client no longer shows nothing while the sound plays: when it is not the DRM master of the display (another program had it) it asks for it again, says so in the log, and ends if it cannot get it, so that systemd starts it again.
- Two clients at once (for example one started by hand next to the service): the newcomer stops the other and ends too, and systemd starts a single one (`SYSDVR_MULTI=1` switches this off, for tests).

### Features
- The "no picture from the console" message has animated dots after "Waiting for the game" (the text stays where it is), so that the screen does not look frozen.

## 1.2.1

### Fixes
- The console screen blinked on at the first connection after the board was started (and the first stream was dropped and started again). The GPU driver took about 3 seconds to load on the first frame (the files were not cached yet after the boot), the USB reading stood still meanwhile, the console gave up waiting after a second, dropped the client and lit its screen up. The GPU is now set up when the service starts, before the console is read. When the console drops a session the client now says so in the log (`the console says hello again`); `SYSDVR_USBTRACE=1` prints every USB read with its time.
- Parser: weighted prediction tables with a weight denominator above 7 (invalid in a stream) are rejected instead of shifting by a huge amount (undefined behaviour). Found by the new parser tests run under UBSan.

- Watchdog: the client tells systemd that it is alive and asks for a 60 second watchdog itself, so a hang (the reader loop stops turning round, or one picture takes over ten seconds to decode) restarts it, not only a crash. An old service file or an old client is not affected.
- Memory: every allocation is checked; a failed one drops the packet or ends the start with a message instead of crashing.
- `tools/fetch-binary.sh` verifies the archive against the `.sha256` file that the release workflow now attaches (an older release without it only prints a warning).

### Features
- After the boot (and when the console is unplugged) the text console shows in English and Russian that everything is running and the Switch can be connected. It sets a Cyrillic console font when `setfont` and the fonts are there (the font grows with the screen), otherwise only the English text is written. `--no-banner` turns it off.
- `tools/readonly-root.sh enable|disable|status`: optional read-only root filesystem (overlayroot) that keeps the SD card from being written to at all (not tested on a real board yet); `install.sh` and `update.sh` refuse to run while it is on.

### Tests
- CI: parser tests under ASan and UBSan (hand-made cases and random damage to the NAL units of a generated stream), a damaged-stream replay, and a weekly fuzz workflow.

## 1.2.0

### Fixes
- Decoder: after a failed picture all buffers are taken back and the streams restarted. A capture buffer left queued used to fail every next picture until the client gave up and systemd restarted it.
- Decoder and parser: an SPS or PPS with an id of 32 or more no longer reads past the SPS table; an invalid Exp-Golomb code (32 zero bits) and more than 16 reference frames are rejected.
- USB: a read that timed out after part of a packet came is treated as a broken packet, not as "nothing received"; the endpoints are forgotten before they are looked up again.

### Documentation
- README: measurements (latency of the board, CPU load, temperature) and a comparison with the other ways to stream a Switch Lite, a tip about a frame rate limiter, and a note on the rare 4K TV that shows nothing before the stream.

### Installation
- `install.sh --video-mode WxH[@HZ]` makes the kernel use that display mode from boot (`off` removes it again), for a TV that sometimes shows nothing before the stream.

### Known issues
- At the first connection the console screen may blink on for a moment and only then turn off. It does not affect the stream. Not fixed yet.

## 1.1.0

### Client
- The picture comes back by itself after the TV is switched off and on or the HDMI cable is replugged; a different display after a replug restarts the client (systemd brings it back). When no display is connected at start the client waits for one instead of exiting every two seconds.
- The sound output is opened again when it was not available at start (the HDMI card was not ready) or stops answering. alsa-lib error spam is gone from the log.
- `--scale fit|none`: when the display has no mode of the video's size, the smallest mode that contains the video is chosen and the picture is fitted to it (it used to be a small centered picture).
- The console is found at once when plugged in (libusb hot-plug event instead of polling once a second), and the log says `SysDVR console connected`.

- When the console sends no video for three seconds (HOME menu, a controller prompt, a system window) the client draws a message on the display (Russian with an English copy) instead of leaving a frozen picture; `--no-notice` turns it off, `install.sh --stock-sysdvr` installs without it for a console with the stock SysDVR. `SYSDVR_PKTSTAT=1` prints packet and frame statistics once a second.
- The client ends the stream (USB reset) when the display is gone for two seconds and waits for a display before streaming, so the console screen is not left off with nobody watching.

### Switch module
- `switch-module/`: the SysDVR sysmodule (USB only, upstream 6.3) with one added feature: the console screen comes back by itself after 2.5 seconds without video (HOME menu, a controller prompt) and goes dark again when the video is back, instead of staying off until the game returns. `switch-module/build.sh` and the `Switch module` workflow build `exefs.nsp` (to replace the file of an installed SysDVR) and `SysDVR-USB-screenwatch.zip` (everything for a console that has no SysDVR yet, unzip to the SD card); the workflow attaches both to a release when it is published.

### Installation and service
- Service options live in `/etc/default/sysdvr-lite`; `update.sh` moves the options of an old unit there. The service unit is hardened (`systemd-analyze security`: 9.4 UNSAFE to 5.6 MEDIUM) and `update.sh` keeps the unit in step with the repository.
- `install.sh --binary` and `update.sh` install a prebuilt Debian 13 arm64 binary from the latest release (built by a release workflow when a release is published), without a compiler or development packages. `--force` lets other arm64 Debian based systems try the installer.

### Known issues
- At the first connection the console screen may blink on for a moment and only then turn off. It does not affect the stream. Not fixed yet, planned for 1.2.0.

## 1.0.0

First stable release: a small C client for [SysDVR](https://github.com/exelix11/SysDVR) that shows a Nintendo Switch on an HDMI display from an Orange Pi Zero 2W, with no PC, X11 or Wayland.

### Client
- SysDVR protocol 02 and 03 over USB, with hot-plug and automatic reconnect.
- Hardware H.264 decoding on the Allwinner H618 (Cedrus, stateless V4L2) with its own SPS/PPS/slice parser. The output is bit-exact with libavcodec on the test streams. A software ffmpeg decoder is the fallback.
- KMS/DRM output without a window system. The GPU (Mali-G31 through EGL/GLES) converts the decoded frames straight into the scanout buffer.
- Audio over ALSA (HDMI) with A/V synchronisation by the console timestamps.
- The console screen is turned off while streaming (`--keep-screen` to disable). When the console is unplugged the display returns to the terminal, and the picture comes back when it is plugged in again.
- Measured on the board: about 14 ms average software latency (25 ms worst) at 720p30, 5-8% of one CPU core.
- `--version` prints the version and the features of the build.

### Installation
- One-command installer, also from `curl ... | sudo bash`: syncs the clock if needed, installs git and the packages from `packages.txt`, clones the repository, sets the CMA pool to 128 MB, builds the client and enables a systemd service.
- `update.sh` pulls the latest code, installs build packages that were removed, rebuilds and restarts the service.
- Supported: Orange Pi Zero 2W with Armbian (Debian based), arm64 only.

### Tools and project
- `tools/doctor.sh` collects a report for bug reports (board, system, USB, decoder, display, audio, service log) without the host name or addresses.
- CI: shellcheck for the scripts, and an arm64 build with a decoder replay test against the reference decoder.
- Issue templates for bug reports and compatibility reports. README in English and Russian.
- Added early 3D-printable dock models for the Switch Lite and board (removed in 1.2.3 after repeated testing).

### Tested on
Orange Pi Zero 2W, Armbian (Debian 13, kernel 6.18), Switch Lite with SysDVR 6.3 (protocol 03) over USB, two Sony TVs and an MSI monitor. Fresh installs and updates were run on clean cards.
