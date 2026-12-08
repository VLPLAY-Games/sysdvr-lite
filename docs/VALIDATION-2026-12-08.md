# Orange Pi NV12: installation, cadence and final minute — 2026-12-08

Branch: `experiment/opi-video-pipeline`, after `3f2c3ce`.
Board: Orange Pi Zero 2W, existing Armbian installation, Linux
`6.18.57-nv12-exp3`. Stream: real 1920×1080 at approximately 30 decoded FPS;
HDMI 1080p60, direct NV12, synchronous presenter. No clock changes, increased
ALSA buffers, frame pacing waits or added video queues.

## Kernel installation and rollback

- Added explicit `--kernel-bundle PATH` support to install/update. Ordinary
  updates still leave the kernel alone; the archive is supplied explicitly.
- Installer checks ARM64, board compatible string, tested running kernel/DTB,
  stock files, usrmerge, space, bundle hashes and module identity. It stages
  exact versioned modules under `/usr/lib/modules` and creates a matching
  initramfs/uInitrd before selecting the boot links.
- Saved the actual previous links and boot environment. Reinstall keeps new
  initramfs files under content-versioned names, preserving previous bytes.
- Standalone installation and manual saved-selection rollback passed.
  Confirmation before reboot was correctly rejected.
- Generated initramfs booted, streamed 1080p30 and was explicitly confirmed.
- A real systemd rollback timer was tested using a temporary runtime-only
  15-second interval. It restored the exact saved links, cleared pending state
  and rebooted; boot ID changed. The previous selection was exp3, not stock.
  The first service waited through its own reboot and was marked SIGTERM on
  shutdown; reboot requests now use `systemctl --no-block reboot`.
- Full `update.sh --no-pull --build --kernel-bundle ... --direct-nv12` passed,
  including nine native CTest targets. Its final content-versioned initramfs
  booted and streamed, then was confirmed. `/lib -> usr/lib` and stock files
  remain intact. The rollback timer is disabled after confirmation.

Limits: this was an existing exp3 installation. Fresh-OS stock-to-custom migration
and a published kernel download were not tested. The five-minute normal watchdog
requires systemd; it cannot rescue a kernel failing before userspace. Physical
microSD recovery remains necessary. Several SSH/ARP outages occurred while the
owner confirmed the game still displayed; the cause is not established.

## Cadence investigation: 90-second session

All 2688 presented frames were traced with CLOCK_MONOTONIC packet arrival,
HDMI submission and vblank timestamps. There were 2691 decoded frames and three
obsolete presentations skipped; no decode failure, NV12 rejection, ALSA underrun,
write error or audio queue overflow.

- Processing: 6.124 ms average, 6.511 ms global p95.
- Arrival to vblank: 19.388 ms average.
- Display intervals: 2254 × approximately 33.33 ms, 216 × 16.67 ms,
  214 × 50 ms, two × 66.67 ms, one × 83.33 ms.
- Of 217 intervals above 42 ms, 194 had an immediately adjacent short interval
  and a regular presented-frame arrival interval. Another 20 were 50 ms with
  regular arrivals but no immediately adjacent short interval. This is consistent
  with 30 FPS arrivals/jitter crossing 60 Hz refresh deadlines, not a 50 ms
  processing cost. It is correlation, not proof of a single cause for every gap.
- Submission to vblank never exceeded 16.865 ms;
  no sample waited over 18 ms after submission. The three larger display gaps
  coincided with approximately 66–68 ms intervals between presented arrivals.
- Input cadence windows also recorded three >42 ms input intervals (max 66.748 ms).
  Maximum USB-reader compressed-queue blocking was only 0.008 ms. The available
  evidence does not identify Switch capture vs USB delivery vs host scheduling.

No additional frame pacing or buffering was enabled. Holding frames to force an
even cadence could increase latency; the owner explicitly rejected that tradeoff.
The renderer remains at the measured low-latency settings. Optional CSV tracing
is disabled during normal service operation.

## Final separate 60-second session

| Metric | Result |
| --- | --- |
| Presented / decoded | 1785 / 1791 |
| Arrival → HDMI submission, mean | 6.152 ms |
| Arrival → HDMI submission, global p95 | 6.562 ms |
| Arrival → vblank, mean | 16.229 ms |
| Arrival → vblank, global p95 / max | 17.707 / 36.077 ms |
| Submission → vblank, mean / max | 10.077 / 12.402 ms |
| Display intervals >42 ms | 6 / 1784 (all approximately 66.67 ms) |
| Obsolete presentations skipped | 6 (all reference pictures still decoded) |
| Decode failures / NV12 rejections | 0 / 0 |
| ALSA underruns / write errors | 0 / 0 |
| Audio queue overflow / stale bytes | 0 / 0 |
| Audio reanchors | 1 (initial startup) |
| Maximum compressed reader queue block | 0.002 ms |

All six long display intervals coincided with approximately 65–67 ms between
presented-frame arrivals; the input windows separately recorded five long
intervals before their final incomplete window. These counts have different
boundaries and presented arrivals omit skipped frames. They must not be treated
as a complete packet-by-packet source diagnosis. The dock did not accumulate a
long rendering queue. Decode windows remained 30.00–30.04 FPS.

ALSA status: 29 RUNNING snapshots, queue delay 32.17–48.67 ms,
mean 42.24 ms. Requested ALSA buffer remains 50 ms. This is device queue occupancy,
not full acoustic latency. The maximum audio write call took 50.048 ms; that is
blocking to feed playback, not an additional measured sound delay. No recovery
was required during either measured session. **After the final benchmark**, the
restored normal worker (PID 2908) logged one `-EPIPE` at monotonic
351.592804 seconds (board wall clock 05:20:20 UTC), remaining_frames=2048.
This is outside the two benchmark counters and proves the rare audio interruption
is still open. It is not included in their zero counts or claimed fixed. Normal
service lacks per-packet tracing, so this event cannot be assigned conclusively
to capture, transport or scheduling. Increasing buffering was not enabled.

CMA free after decoder startup was approximately 65.1 MiB; larger values at
startup/shutdown reflect decoder allocation/release. No new runtime DRM/USB
fault was found in the captured kernel log; known boot pinctrl warnings remain.

## Outcome and remaining scope

The explicit install/update/boot/confirm and userspace rollback paths passed on
this board. The ~6.15 ms dock processing baseline is retained, with no buffering
increase. Cadence is still affected by refresh phase and bursty input; no claim
of perfectly even output or repaired upstream delivery is made. Rare audio gaps
still need a longer reproduction if they return.

Nine host and nine native CTest targets passed; frozen SysDVR 1.3.1 inputs remain
unchanged. Production manager/client were restored and left streaming; diagnostic
workers are not the normal startup path. No release/tag/main merge was made.
Physical profile/USB/HDMI lifecycle regression and clean-system kernel migration
remain separate release checks.

Raw logs/CSV/JSON and boot evidence are retained locally in
`project-notes/release-2.1.0/run-2026-12-08/` outside the public repository.
These measurements exclude Switch capture/encoding, preceding USB transfer and
monitor processing; they are not controller-to-photon latency.
