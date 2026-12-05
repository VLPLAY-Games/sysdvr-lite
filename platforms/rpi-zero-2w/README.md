# Raspberry Pi Zero 2 W port — experimental, hardware validation in progress

This branch adds a **separate board port**, not a supported 2.0.0 release target.
It starts from sysdvr-lite `0466012` (2.0.0 plus MyPage/size-restart fixes).
The separate Frame Tap 0.7.26 / PR #125 work remains in its existing worktree;
this port does not install or depend on that migration.

## Hardware and limits

| Item | Zero 2 W / consequences for this dock |
| --- | --- |
| SoC | BCM2710A1 in RP3A0, four Cortex-A53 cores at 1 GHz; less CPU headroom than OPi H618 |
| RAM | 512 MB LPDDR2 shared with firmware/GPU; OPi RSS alone cannot establish the memory margin |
| Decoder | Hardware H.264 / MPEG-4 decode specified at 1080p30; H.265 is not the target |
| Graphics | VideoCore IV, OpenGL ES 2.0; vc4 KMS / Mesa, not Panfrost / Cedrus |
| HDMI | One mini-HDMI, video + audio up to 1080p60 output; display refresh is different from decode FPS |
| USB | One USB 2.0 OTG data port, separate micro-USB power input; requires **host OTG adapter**, not a gadget cable/setup |
| Power | Manufacturer specifies 5 V / 2.5 A input; Switch charging is not implemented/guaranteed by this port |
| Connectivity | 2.4 GHz Wi-Fi b/g/n, Bluetooth 4.2/BLE; no Ethernet port; streaming remains USB only |
| Other | microSD, CSI-2 connector, unpopulated 40-pin header; no analogue headphone jack |
| Cooling | No thermal/performance guarantee before sustained load; inspect throttling and undervoltage on hardware |

Initial test targets: **720p30 and 1080p30**. 720p60 (including our HOME60 mode)
is an **unvalidated target**, not promised by the 1080p30 product specification.
1080p60 streaming is outside this port's target. Do not infer latency from pixels
per second or compare measured OPi latency directly with this untested port.

## Implementation

- Native **stateful V4L2 M2M** H.264 backend, normally `bcm2835-codec` at
  `/dev/video10`; auto-discovery verifies driver, streaming/M2M capabilities and
  H.264 compressed OUTPUT support so an encoder/ISP/webcam is not selected.
- Whole Annex-B access units go to firmware; no Cedrus media-request controls.
- Negotiates single-memory-plane **linear NV12**, MMAP queues, exports CAPTURE
  buffers as DMA-BUF. Existing EGL/GLES conversion and DRM presentation are reused.
  This is hardware decode + GPU conversion, **not direct YUV-plane scanout**.
  If export/import is unavailable the existing CPU conversion fallback can be
  used; acceptable performance of that fallback is not established.
- CAPTURE is requeued after the synchronous sink callback completes. Output
  timestamps are preserved. Queue waits are bounded to let firmware receive
  multiple AUs during startup; the 20 ms limit is not a mandatory delay per frame.
- Frame Tap's existing IDR/geometry restart, audio pipeline, USB transport,
  source manager, waiting screens and language setting are reused.
- SysDVR builds separately against its original frame ABI with the Pi backend;
  its original source files, console module and OPi build inputs remain unchanged.
  No FFmpeg software fallback is silently selected.
- HDMI DRM and ALSA names are resolved at boot, including KMS on `card1` and
  `vc4hdmi` rather than assuming OPi `card0` / ALSA `HDMI`.
- The Pi ACT LED is left to the OS for now (`SYSDVR_LED_PATH=none`), rather than
  applying OPi `green:status` paths. OPi defaults are unchanged.

Only the progressive, 8-bit H.264 streams used by these console clients are the
intended input. The small shared SPS parser has the existing stream restrictions;
this is not a general media player. Unexpected in-band geometry/source changes
fail the worker for controlled recovery; the normal Frame Tap resolution change
reopens the decoder at an IDR. **These paths still need hardware validation.**

## Installation on the Pi (when ready to test)

Use **Raspberry Pi OS Lite 64-bit**, with the Raspberry Pi kernel and firmware
providing `bcm2835-codec`, vc4 KMS, Mesa EGL/GLES/GBM and HDMI ALSA. No desktop
compositor should own DRM. A generic Debian/mainline-only image is not a verified
substitute. The original 32-bit Pi Zero is not supported by this recipe.

From a checkout of `feature/rpi-zero-2w`:

```sh
sudo platforms/rpi-zero-2w/install.sh --language en
sudo reboot
```

The installer checks the actual board/model, builds with **one job** for 512 MB,
then installs the clients and systemd coordinator. It backs up
`/boot/firmware/config.txt` to `config.txt.before-sysdvr-rpi` on its first edit and
adds a managed `[all]` block:

```ini
gpu_mem=128
dtoverlay=vc4-kms-v3d,cma-128
dtoverlay=dwc2,dr_mode=host
```

Existing active gpu_mem/KMS/FKMS/dwc2 entries are commented out, other settings
are retained. Configs with active `include` files and cmdlines with custom CMA
or USB gadget module loading are rejected for deliberate preparation first.
No connector sysfs writes, live modeset forcing, clock overclock, hub reset or
Switch file modification is performed. First installation enables the service
for the **next boot**; it does not start it against unapplied boot settings.
The HDMI login terminal (`getty@tty1`) is disabled and masked: otherwise its late
startup can reset graphics mode and replace the waiting screen with a console.
Administration remains available over SSH. The fallback screen supports the
Pi's RGB565 fbdev format as well as the OPi's 32-bit format.

`gpu_mem=128` is the initial firmware budget; **CMA=128 MiB is a separate Linux
contiguous allocation pool**. These are not the same pool. Neither value proves
that 1080p30 has sufficient margin. Measure `MemAvailable`, CMA, firmware memory,
GPU conversion and throttling together. Prefer a Lite image; a desktop and
background services consume that limited budget. No swap configuration is changed.

Use the same console-side USB module as the OPi dock. Only **one** of SysDVR or
Frame Tap may own the Switch USB interface. No new Switch-side patch is required
for this board port; existing profiles remain available.

## Updating and troubleshooting

Update this branch/checkout explicitly, then run its updater:

```sh
git pull --ff-only
sudo platforms/rpi-zero-2w/update.sh
# Change language while updating:
sudo platforms/rpi-zero-2w/update.sh --language ru
journalctl -u sysdvr-rpi-devices -u sysdvr-dock -u sysdvr-dock-frametap -u sysdvr-lite -f
```

Do **not** use main's `install.sh`, main's updater, or OPi release binary archives.
The root updater refuses a Pi installation marker. The Pi updater deliberately
does not pull `main` or download release binaries. `/run/sysdvr-rpi.env` contains
boot-detected device settings and is loaded by all four units. The normal
`/etc/default/sysdvr-lite` continues to contain the language setting. Device
settings from the generated file take precedence over legacy OPi defaults.

Useful read-only checks on the future Pi:

```sh
v4l2-ctl --list-devices
aplay -l
cat /run/sysdvr-rpi.env
grep -E 'MemAvailable|CmaTotal|CmaFree' /proc/meminfo
vcgencmd get_mem gpu
vcgencmd get_throttled
```

Rollback: stop/disable `sysdvr-dock.service`, remove the Pi service drop-ins and
`sysdvr-rpi-devices.service`, restore the saved config.txt if appropriate for your
setup, remove `/etc/modules-load.d/sysdvr-rpi.conf`, `/etc/sysdvr-rpi-zero-2w`,
then daemon-reload and reboot. Do not install OPi binaries as a Pi rollback.
To restore the HDMI login terminal, run `sudo systemctl unmask getty@tty1.service`
and `sudo systemctl enable --now getty@tty1.service` after stopping the dock.

## Initial hardware validation — 2026-12-05

On a Zero 2 W Rev 1.0 with Raspberry Pi OS Lite 64-bit / kernel
6.18.65+rpt-rpi-v8, the native build and all four CTest checks passed.
The waiting screen survives reboot after disabling tty1 getty; RGB565 fbdev
fallback preparation works. Frame Tap 720p video and HDMI sound were confirmed
by the tester. A first minute in a game showed roughly 28–30 decoded/presented
FPS without a client restart; this is not yet a latency or audio-quality pass.

Hardware testing found and fixed empty V4L2 event queues returning ENOENT and
firmware SOURCE_CHANGE requiring CAPTURE reallocation. A 100-AU local sample
produced 98 decoded frames (the tail remained buffered) in about 0.88 seconds.
Pi clients use 16 KiB USB reads: 256 KiB reads corrupted framing on this DWC2
setup; a 10-second receive-only retest with 16 KiB reads completed without a
parser error. The OPi read size remains unchanged. Pi presentation does not use
the synchronous decoder's queued-AU skip heuristic, which discarded most
firmware-delayed pictures during the first live test.

Latency is visibly higher than OPi and remains under investigation. CMA free
fell to approximately 3 MiB in the 720p test despite normal RAM being available;
**128 MiB CMA has not been shown sufficient for 1080p**. No undervoltage or
throttling was reported during these initial checks. HOME60, sustained load,
audio stability and SysDVR have not passed hardware validation yet.

A subsequent **temporary HDMI 720p60 output** test of the 720p30 game restored
approximately 30 shown FPS, reduced GPU conversion from about 16 ms to 8–9 ms,
and measured arrival-to-vblank window means of approximately 32–48 ms after
startup (including spikes, not an end-to-end comparison with OPi). The tester
reported improved responsiveness and normal sound. CMA free was about 42–45 MiB
in that test. The 720p output override is a runtime experiment, not the default
installer configuration and not validation of 1080p streaming.

The next stock-clock **1080p30 input / 1080p60 HDMI** test completed a
60.5-second window with one worker PID, 29.57–30.05 decoded/presented FPS,
about 9.5% of one CPU core, 55.8–56.4 C, and approximately 24 MiB CMA free.
Arrival-to-vblank means were mostly 72–77 ms (one 84 ms window; maximum
148 ms). GPU conversion took approximately 21–24 ms per picture.
Follow-up page-flip measurements confirmed approximately 30 FPS on HDMI but
uneven pacing: intervals ranged from 16.7 to 66.7 ms; two warmed-up 150-flip
windows contained 39 and 50 gaps above 42 ms. The tester noticed reduced
smoothness. **This is an initial functional pass, not acceptable final pacing
or latency validation.** Audio soak and reconnect coverage remain pending.

Overclocking was researched but not applied. The observed CPU is lightly
loaded; V3D rendering and frame scheduling deserve attention before an ARM
overclock. Any later V3D/SDRAM experiment must be measured individually against
this stock baseline; a clock increase cannot be assumed to fix buffering or
uneven pacing. See the official
[frequency controls](https://www.raspberrypi.com/documentation/computers/config_txt.html#overclocking-options).

## Earlier host validation

Prepared and compiled on an **x86-64 Linux host**, not a Raspberry Pi. The module
is compiled against each client's separate frame ABI. Host checks cover protocol,
PCM queue, coordinator, boot configuration editing and device-name discovery.
They do **not** validate bcm2835 ioctl/firmware behavior, ARM hardware execution,
DMA-BUF import, sound, memory consumption, stability or latency.

Pending on a real Pi:

1. Boot with and without HDMI; decoder/card discovery; waiting screen and language.
2. SysDVR 720p30 and Frame Tap 720p30, then Persona/Witcher 1080p30 as appropriate.
3. HOME60 separately, without claiming support from the 1080p30 specification.
4. Profile changes, HOME/dialog/Album/Controllers/MyPage and game-return audio.
5. USB/HDMI unplug/replug; watchdog and recovery; no competing DRM owners.
6. Minute latency/audio tests, then sustained run: CMA/RAM/firmware memory,
   undervoltage/throttling, CPU and whether DMA-BUF/GLES is actually active.

## Primary sources checked 2026-12-04

- [Product specification](https://www.raspberrypi.com/products/raspberry-pi-zero-2-w/)
- [Zero hardware documentation](https://www.raspberrypi.com/documentation/computers/zero.html)
- [Product brief (power, decoder, RAM)](https://pip-assets.raspberrypi.com/categories/584-raspberry-pi-zero-2-w/documents/RP-008359-DS-1-raspberry-pi-zero-2-w-product-brief.pdf)
- [Raspberry Pi kernel bcm2835-codec implementation, rpi-6.12.y](https://github.com/raspberrypi/linux/blob/rpi-6.12.y/drivers/staging/vc04_services/bcm2835-codec/bcm2835-v4l2-codec.c)
- [Official overlays reference (vc4 KMS CMA and dwc2)](https://github.com/raspberrypi/linux/blob/rpi-6.12.y/arch/arm/boot/dts/overlays/README)
- [Firmware GPU memory documentation](https://www.raspberrypi.com/documentation/computers/legacy_config_txt.html#gpu_mem)
- [Boot configuration documentation](https://www.raspberrypi.com/documentation/computers/config_txt.html)
