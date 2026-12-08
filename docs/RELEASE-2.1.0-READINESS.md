# 2.1.0 release readiness

This is the 2.1.0 validation checklist and historical preparation record. Release
publication does not imply every configuration or item below has been validated.
Current results are in [the final report](VALIDATION-2026-12-08.md); open limits
remain in [known issues](KNOWN-ISSUES.md).

## Established baseline

- Orange Pi Zero 2W, Armbian, separate Linux 6.18.57-nv12-exp3 kernel.
- DE33 coefficient SRAM access fix; opt-in NV12 on physical VI0.
- Correct native 1080p and 720p -> 1080p synthetic bars/gray ramp, including
  crop of 1088 coded lines to 1080 visible lines. Owner visually confirmed.
- Real 1080p30 video/audio passed short runs; dock packet-to-HDMI processing
  about 6.14 ms vs 13.49 ms with GPU conversion. These exclude Switch encoding,
  preceding USB transfer and monitor processing. See [measurements](NV12-VALIDATION.md).
- Stock kernel and GPU client preserved. Frozen SysDVR 1.3.1 guard passes.

## Gates still requiring results

| Gate | Required evidence |
| --- | --- |
| Presentation cadence | Same-session GPU/NV12/GPU; input-gap and queue measurements alongside >42 ms display gaps. Establish whether NV12 adds stalls. |
| Continuous stability | At least the requested 10-minute 1080p30 session, final error/audio counters, no unexpected worker exit, temperature/CMA trend. Longer usage remains useful. |
| Profiles | Real 720p30, 720p60 and 1080p30. HOME60 is distinct from a 60 FPS game. |
| Buffer lifetime | Repeated game/HOME/system-dialog/overlay transitions and resolution changes; no retained old image, corruption or crash. |
| Recovery | Real USB and HDMI unplug/replug, cold boot, screen-off/backlight behavior, manager recovery. Software worker restarts do not substitute for physical tests. |
| GPU fallback | Stock kernel with opt-in requested; rejected/unsupported direct frame; normal output resumes without leaking a scanned decoder buffer. |
| Installation/update | Publish a verified versioned kernel/modules bundle and safe explicit opt-in install/confirm/rollback; exercise on the board. Client updater currently does not install the kernel. |
| Release artifacts | ARM64 clients, runtime packages, source, checksums and bilingual install/update notes; version strings and tag only after acceptance. |

## Kernel distribution constraints

Do not extract module archives at `/`. Stage first, then copy only the exact
versioned directory into `/usr/lib/modules/`; preserve `/lib -> usr/lib`.
Keep the stock Image, initramfs, modules and boot configuration. Preserve the
existing board DTB unless a separately validated replacement is required.

Select new boot links only after checking image/module hashes, board model,
architecture, free space and successful generation of the matching initramfs.
Activation and rollback must both preserve existing unrelated boot arguments.
Confirmation must test the running kernel, actual video, HDMI audio and network.

A systemd timer can revert an unconfirmed kernel only if it reaches userspace.
It cannot rescue a kernel that never boots. No automatic bootloader fallback has
been established on this board; physical microSD recovery remains necessary.

Do not silently make this experimental kernel mandatory in the general updater.
The default GPU path must remain available on stock kernels. Raspberry Pi's
experimental port and USB power/charging hardware are separate from these tests.

## Current validation run

On 2026-12-07 the owner requested a maximum 40-minute work window, then shortened
the continuous run to 10 minutes because the Switch may disconnect. Plan:
120 s GPU + 120 s NV12 + 120 s GPU, then 600 s NV12 in one receiver/audio session.
Mode changes do not reboot, modeset, change clocks or restart USB capture.
A disconnect is recorded as an interrupted test, not a stability pass.

The board was initially unreachable even by ARP. After the owner's reboot,
SSH and 1080p30 recovered. The previous persistent journal ends during startup;
no cause of the network loss is established. Do not label it a kernel/GPU crash
or a proven harmless Wi-Fi fault from the available evidence.

## Repeating the diagnostics

`dock/tests/hardware-video-run.sh` is an explicit root-only hardware runner, not
an installer. It stops the coordinator temporarily and restores it on exit.
It only accepts the exp3 test kernel on Orange Pi Zero 2W, requires a fresh
output directory and never writes boot configuration, module files or clocks.
The first current run used the local research controller; this reusable runner
adds readiness/error checks and needs its own hardware acceptance before use
as a release check.

Analyze `combined.log` with `python3 tools/analyze-video-run.py combined.log`.
It preserves each GPU/NV12 segment separately. Counts from different window
boundaries are descriptive, not a per-frame causal correlation.

During the current run the board's wall clock stepped forward; `/proc/uptime`
and process elapsed time confirmed the test duration had not grown by an hour.
Client video timestamps use CLOCK_MONOTONIC, so these latency/cadence measurements
are unaffected by a wall-clock correction. For later runs the reusable controller
records uptime at each phase boundary alongside the wall-clock label.

## Result of the current bounded session

The600s NV12 stage and all three120s comparison stages completed. Processing
improvement is confirmed; memory/CMA stayed constant. Final counters found two
audio underrun/write-recovery events and the display cadence remained uneven.
See [the follow-up results](NV12-VALIDATION.md#follow-up-gpunv12gpu-and-ten-minute-nv12-2026-12-07).
Consequently the continuous test is measured but **not a clean acceptance pass**.
A release tag/main merge was not made. Next investigate the input/audio gap and
cadence, then perform profile/transition/hotplug and kernel install/rollback
acceptance. The generated staging bundle is verified offline, not installed.

## Installer/updater follow-up

Source updater and reinstall paths now preserve a saved NV12/GPU preference and
use transactional client deployment. Both full source commands passed on the
existing Orange Pi; injected deployment rollback and audio EPIPE/EAGAIN/partial
write recovery tests pass on host and ARM64. Recovery now smooths resumed audio
without enlarging its buffer or delaying playback; source gaps are not fixed.
See [installation/update changes and limits](INSTALL-UPDATE-2.1.0.md). Kernel
activation, a fresh-OS installation and binary-asset installation remain separate
from the tested client update/reinstall. No release was published.

The later local ARM64 binary-package path also passed checksum/extraction/staged
deployment. This closes that local client-package check; downloading a future
published asset and installation on a fresh OS remain untested. The 136ms input
gap and phase-dependent presentation cadence remain open by design; increasing
buffering/latency was explicitly declined by the owner.

## Explicit kernel installer follow-up, 2026-12-08

A board-restricted opt-in kernel installer now exists, exposed by install/update
as `--kernel-bundle PATH`. It is not a mandatory kernel change or a published
kernel download. It preserves usrmerge, stock files, DTB, unrelated boot
arguments and the actual previous boot selection. Generated initramfs files have
content-versioned names to preserve rollback even on a same-version reinstall.

The existing exp3 test board accepted staging, initramfs generation, boot and
confirmation. A real rollback timer with a temporary 15-second interval restored
the saved selection and rebooted. Host rollback and reinstall-preservation tests
pass. This closes those bounded checks, not clean-OS stock-to-custom migration,
bootloader recovery, arbitrary Armbian compatibility or published-asset delivery.
See [installation details](INSTALL-UPDATE-2.1.0.md#explicit-kernel-installation-2026-12-08-candidate).
