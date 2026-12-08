# Experimental Orange Pi video pipeline

Branch: `experiment/opi-video-pipeline`. The original SysDVR source, build and
console module are unchanged. This is not the release default.

## Modes

- `SFT_PARALLEL=0` (default): synchronous decoder and renderer.
- `SFT_PARALLEL=1`: render on a separate thread, with one latest decoded frame
  waiting. Every compressed picture is still decoded. Superseded decoded output
  is released; it never creates an unbounded display queue.
- `SFT_DIRECT_NV12=1`: try an unused atomic NV12 overlay with BT.709 limited-range
  and explicit placement above the primary plane. If the kernel does not expose
  these capabilities, retain the normal DMA-BUF -> GPU -> RGB path. The direct
  branch is capability-gated. Live 1080p30 is validated with the opt-in exp3 kernel;
  stock kernel capability probing retains GPU conversion.

Decoder capture buffers have atomic renderer leases separate from H.264 reference
ownership. Reset and waiting transitions are synchronous render-thread barriers;
all queued/active old frames are retired before decoder replacement. The renderer
owns the EGL context. Direct scanout holds its own lease until a blocking atomic
commit has replaced or disabled the displayed buffer.

Before reusing an RGB target, the pending page flip is retired. An unresolved
flip timeout ends the worker instead of treating an in-use buffer as free.

## Same-session comparison

With `SFT_PARALLEL=1`, set `SFT_RENDER_SERIAL=1` to make decoder submission wait
for the renderer to finish. SIGUSR1 toggles that waiting at the next decoded
frame, leaving USB, encoder negotiation, EGL and HDMI mode intact. This is a
diagnostic control, not a public user setting. It isolates overlap from changing
the USB stream's phase. Reset/shutdown still use barriers in either mode.

## Measurement

`SYSDVR_LATENCY=1` measures completed packet arrival **before** the compressed
queue wait through to HDMI vblank. Windows contain 150 presentations and report
mean, p50, p95, maximum, actual vblank cadence and intervals over 42 ms.
It also reports packet arrival -> HDMI submission separately from vblank wait. A 42 ms
threshold is meant for 30 FPS tests. The production release had the timestamp
field but did not populate it in the continuous receiver; this experiment does.
`SYSDVR_LATENCY` also logs completed-packet arrival gaps and maximum wait before
decode in 10-second windows. Comparing input and presentation gaps helps locate
backlog, but the windows differ and cannot identify individual corresponding
frames. A 42 ms input gap is diagnostic for 30 FPS, not an error threshold for
every supported frame rate.
`SYSDVR_PROF=1` reports GPU conversion separately. Stream counters name submitted
frames explicitly; asynchronous submissions are not necessarily presentations.

Use the same game/profile/HDMI timing and a clean minute after startup, then
repeat synchronous mode to audit refresh phase drift. These metrics exclude
console capture/encoding, USB time before a complete packet and panel processing.
Do not call a phase-dependent difference a guaranteed latency improvement.

## Stock-kernel NV12 limitation (historical development baseline)

Observed kernel: `6.18.57-current-sunxi64`, built-in sun4i DRM and sun50i planes.
All three DRM planes advertise RGB formats, no NV12. The Armbian sunxi-6.18 patch
`0032-drm-sun4i-vi_layer-Limit-formats-for-DE33.patch` explicitly removes YUV:
chroma upscaling requires scaler support, which is unfinished for DE33. The planes
configuration in `0035-drm-sun4i-Add-planes-driver.patch` uses `scaler_mask = 0`.
Even native-size NV12 needs chroma reconstruction. Merely adding NV12 to the
format list or changing that mask is not a validated driver implementation.

A kernel effort must cover VI scaler register mapping and channel ownership,
chroma phases/coefficient setup, clock/routing, CSC and atomic validation. It
needs both 1080p 1:1 and 720p->1080p tests, color patterns, crop edges, lifecycle,
HDMI reconnect and fallback. Since this is built into the kernel, it also needs
a separately bootable kernel/DTB and an independently tested rollback path.
Later sections document separately booted experimental kernels; no clock tuning
or forced display sysfs operations are required.

Sources:
- https://github.com/armbian/build/tree/main/patch/kernel/archive/sunxi-6.18/patches.drm
- https://www.kernel.org/doc/html/next/gpu/drm-kms.html

## Validation

Host AddressSanitizer checks pass with leak detection disabled because the host
sandbox's ptrace environment prevents LeakSanitizer from running. Native Orange
Pi tests pass, including renderer ownership, latest-frame replacement, reset
barriers, shutdown and failed startup. Hardware A/B results are recorded below.

## Hardware results, 2026-12-06

Initial separate-process 1080p30 minutes gave 24.01 ms synchronous, 19.39 ms
parallel, then 15.86 ms synchronous again. This does not demonstrate a parallel
latency win: the display phase drifted across runs.

A subsequent single USB/EGL session compared serialized renderer completion
against overlapping decode/render without renegotiating the stream:

| Mode | Arrival -> HDMI submission | Arrival -> vblank | CPU, one core |
| --- | --- | --- | --- |
| Serialized | 13.436 ms | 22.012 ms | 5.97% |
| Parallel | 13.438 ms | 19.874 ms | 5.84% |

Each valid mode ran for about 61 s at 1920x1080, about 30 FPS, with the same worker
PID, no restart and no emergency audio events inside those two windows. The
vblank difference follows the gradual phase drift; the processing time differs
by only 0.002 ms, so **no latency improvement is established for this workload**.
At 30 FPS each frame arrives about 33.3 ms apart, leaving ample slack after the
13.4 ms processing path. Overlap mainly offers capacity during bursts, which
these tests do not validate as a perceptual improvement.

The third same-session control was invalid: the second diagnostic SIGUSR1 hit
the default action because POSIX signal() semantics reset the handler. It was
excluded; handlers were replaced with persistent sigaction and the toggle uses
a lock-free atomic. The signal issue belongs to test instrumentation, not a
measured renderer crash. Ordinary restart-based and the first two same-session
measurements remain archived, including their startup/phase limitations.

The native driver capability probe explicitly rejected direct NV12 and used GPU
conversion. Direct NV12 is **not achieved** on this kernel. No unsupported plane
format was forced, no kernel or boot image was replaced. With no demonstrated
latency gain, the normal green-edge-fixed binary is restored after the experiment.
The experimental code is kept on its isolated branch, off by default.

A descriptive fit to the two valid same-session blocks gives phase drift of
-0.03410 ms/s and a parallel-mode step of -0.00414 ms, with 0.060 ms residual RMS.
It is a fit of correlated window means, not a confidence interval, but corroborates
that the apparent 2.14 ms vblank improvement is explained by phase drift.

After fixing sigaction, two SIGUSR1 toggles preserved the same hardware worker
PID (9133). The original binary was then restored and SHA-256 verified against
the backup (`6123c3ecb1c742abd465816a712bd03ff72201f05de95565e3cedb6f008ea8fb`).
The experimental systemd drop-in was removed; normal 1080p30 resumed and the
last framebuffer row contained zero green pixels in the edge diagnostic.
No release or main branch was changed.

## Driver development started, 2026-12-06

An opt-in, physical-VI0-only kernel candidate is now in
[`dock/kernel/de33-nv12`](../dock/kernel/de33-nv12/README.md). It adapts archived
Armbian 6.12 scaler enable sequencing to the 6.18 shared-plane layout and fixes
DE33 coefficient step selection. The candidate has an exact-source dry-run and
an x86_64 object compilation check against 6.17 headers; it is not target-built
or hardware-tested. The existing kernel and stable dock worker remain installed.
See that directory for source provenance, limits and remaining deployment work.

## NV12 hardware attempt, 2026-12-07

A full ARM64 kernel was built from Linux 6.18.57 and the installed Armbian series,
then tested as `6.18.57-nv12-exp1`. Both the disabled/enabled opt-in boots worked;
DRM accepted and presented a native-size NV12 test pattern on plane 33. However,
the user photo reveals wrong colors and a thin green bottom edge. Therefore
**direct NV12 remains unusable**, with no measured performance benefit claimed.
Testing the real stream and 720p scaling was stopped at this validation failure.
The original boot selection was restored; all experimental artifacts are isolated.
See the driver README for the exact base, image hash and remaining investigations.

## Successful exp3 follow-up, 2026-12-07

The isolated LUT SRAM access fix passed synthetic colors, gray ramp and 720p->1080p scaling, then live 1080p30. In one USB session, GPU/NV12/GPU arrival-to-submission means were **13.477 / 6.182 / 13.494 ms** (~60s of full windows each). Processing saving is **7.304 ms, 54.2%**. Corresponding vblank means **21.742 / 18.889 / 16.752 ms** drifted across the run, so an equal visible-latency improvement is NOT established. Entire session had zero audio underruns/write errors/queue overflows and no NV12 rejection. User confirmed picture/sound normal in actual NV12. Stock kernel restored afterwards; production worker unchanged. Direct mode remains opt-in experimental; long stability and transitions remain pending. Earlier failed exp1/exp2 results above are historical, not the current exp3 color result.

## Current deployment and two-minute acceptance, 2026-12-07

The owner requested that exp3 direct NV12 remain enabled on the test Orange Pi.
The custom boot selection and a Frame Tap systemd drop-in now persist; the
original kernel and production executable are preserved. This is a test-board
deployment, not a change to release defaults or the installer. Parallel rendering
remains disabled because its processing benefit was not established.

Two-minute 1080p30 results: **6.143 ms** arrival-to-submission and **12.549 ms**
arrival-to-vblank, with 23/3600 presentation intervals above42 ms. No decode
failure, NV12 rejection, audio underrun, write error or queue overflow occurred.
ALSA queued42.192 ms on average, not full audio latency. Following a controlled
client restart, presentation timing became more irregular; further cadence and
transition testing remains necessary. See [complete validation](NV12-VALIDATION.md).

SIGUSR2 is an experimental same-session GPU/NV12 diagnostic toggle. It changes
the requested path at the next frame, keeping USB/ALSA active. A requested NV12
mode alone is not proof of direct scanout: verify the plane candidate, successful
commits, absence of rejection and actual frame statistics.

### Per-frame cadence evidence

For an explicit diagnostic session, `SYSDVR_LATENCY=1` together with
`SYSDVR_VIDEO_TRACE=/absolute/new-file.csv` records monotonic nanoseconds for
packet arrival, HDMI submission and vblank of each presented frame. Existing
files are not overwritten. Analyze with `tools/analyze-frame-trace.py` after a
normal receiver exit flushes stdio. This is optional measurement, not a playback
queue or timing change. Presented-frame arrival intervals omit frames skipped
before presentation; the separate input cadence counters still cover decoded
input packets. An adjacent 50/16.7 ms pair with regular input is evidence of
refresh-boundary quantization, not proof of a universal root cause or a reason
to hide genuinely missing frames. Even pacing by waiting can raise latency and
has not been enabled.


## Release 2.1.0 scope

The measured synchronous direct NV12 path is an explicit opt-in feature in 2.1.0. Parallel rendering remains optional/experimental. Default GPU output is retained, and unsupported capabilities fall back to it. See [final validation](VALIDATION-2026-12-08.md) for cadence/audio limits and [installation](INSTALL-UPDATE-2.1.0.md) for the board-restricted kernel path.
