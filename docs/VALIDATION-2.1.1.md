# Orange Pi 2.1.1 reliability candidate — 2026-12-09

**Release status:** the final 2.1.1 build restores the reference-preserving queue and excludes every transition-holding experiment. The failed candidates and rollback below are historical; see the final release control section at the end.

Release 2.1.1 includes the waiting-screen, reliability, timing, NV12 cache and lazy GPU changes. The attempted nonblocking overflow policy (audit item 5) is withdrawn; the original queue/backpressure policy remains.

## Changes

| Audit item | Result |
| --- | --- |
| 1: DRM failures | A failed modeset/page flip marks video failed without advancing the back buffer or clearing first-frame state. Initial NV12 setup also advances past the primary background buffer so later GPU fallback cannot draw into that scanned buffer. |
| 2: H.264 bounds | SPS/PPS IDs, narrow Exp-Golomb fields, frame-number/POC shifts, reference counts and coded geometry are checked before narrowing kernel controls. Empty/truncated headers fail safely. |
| 3: Cedrus completion | The V4L2 device is nonblocking. Request timeout/error returns before dequeuing; OUTPUT index/error flags and request reinitialization are checked. The existing 500 ms failure timeout is unchanged. |
| 4: Independent audio recovery | Missing/broken HDMI audio clears only the obsolete PCM generation. Fresh audio retries the output device; video continues. Reopening uses an in-place fade, with no added samples. |
| 5: USB head-of-line blocking | The attempted drop/IDR recovery caused a real menu-transition loop and is excluded. A full two-slot queue uses the original cancellable backpressure; queued reference pictures are preserved and reader waits are reported. Shared-parser audio/status blocking is not claimed solved. |
| 6: Measurement boundaries | Contributing USB read completions, assembly, enqueue/dequeue, decoder-ready callback, presentation start, submission and vblank have separate monotonic timestamps. |
| 7: Installation transaction | Both dock executables, the frozen SysDVR executable, units and service options are staged and restored together on failure. Notify readiness and a stable worker PID are required; a running manager alone is insufficient. |
| 9: Lazy GPU initialization | A compatible direct-NV12 candidate skips EGL/GBM/shader setup. Actual GPU fallback initializes it in the drawing thread; a failed fallback still fails video closed. |
| 10: NV12 framebuffer cache | Bounded imports keyed by allocation identity and geometry; clear/reset retires scanout before invalidating the cache. Only the currently scanned decoder buffer holds a reuse lease. |
| 8: Actual renderer | The diagnostic mode follows successful NV12 or GPU submission, including GPU fallback. The idle-screen suffix still describes the saved preference before a stream arrives. |

Queue capacities, the 50 ms ALSA buffer, normal frame scheduling, console binaries and kernel/boot configuration are unchanged. These fixes do not establish a new latency measurement. Kernel installation remains a separately requested operation; package installation/build-source changes and power-loss recovery are outside the client-file rollback transaction.

## Checks

- Host Release build: all 13 CTest targets pass.
- Host AddressSanitizer/UndefinedBehaviorSanitizer build: all 13 targets pass with `UBSAN_OPTIONS=halt_on_error=1`. LeakSanitizer was disabled because the host sandbox uses ptrace; this is not a leak-check result.
- Native Orange Pi arm64 Release build: all 13 targets pass, including fault injection for failed DRM submission, invalid H.264 headers, request timeout/dequeue failures and audio-device failure/recovery.
- Deployment fixtures cover success, preserved NV12 preference, failed restart, unhealthy worker and restoration/removal of legacy executable/options/unit files.
- ShellCheck (warning severity), shell syntax, `git diff --check` and the frozen SysDVR 1.3.1 integrity check pass.
- Actual Cedrus hardware decoded the previously recorded 1280×720 Frame Tap capture: **568 frames, result=ok**. No live Switch or game audio was used for this check.
- Actual deployment rollback was tested with an intentionally failing waiting executable and altered staged options/renderer preference. Deployment rejected it, restored the checked executable/configuration/unit hashes, and brought the working waiting service back.
- The final candidate was then rebuilt, retested and deployed. The source manager and notify waiting worker are active, with no worker restarts in the final observed state. The installed Frame Tap executable matches the native build checksum. Saved direct-NV12 preference is preserved.

## Waiting-screen follow-up

The version is anchored to the bottom-right screen corner. The audio-device details now include the active HDMI resolution and refresh rate calculated from KMS timings (not stream FPS). Missing, truncated or checksum-invalid EDID adds a red third status row; valid EDID with unknown audio capabilities is kept separate. English/Russian 1080p and English 720p layouts were rendered and visually checked. The existing 13 host/native checks are repeated for the UI build.

## Initial candidate validation for items 9–10

At this stage hardware playback and benefit measurements were still pending; the later live run is recorded below.
The running game is intentionally left on the previous ingress/timing process.
The optimized executable is installed atomically for the next ordinary worker
start. There is no live service restart or GPU/NV12 toggle for this follow-up.

## Remaining live validation

The initial reliability/UI work was validated without a Switch. The later ingress/timing follow-up is additionally exercised during a live game (results below). Real HDMI audio-device removal/recovery and forced NV12/GPU transitions remain untested in that live run. Passing replay/unit tests or a short game run does not demonstrate the absence of rare underruns.

The user identified the earlier console freeze as undervolting-related. These changes do not attribute that freeze to the dock.


## Live ingress/timing follow-up — 2026-12-09

Host Release and ASan/UBSan (LeakSanitizer disabled under ptrace), and native arm64 Release builds pass all **14 CTest targets**. The new ingress test fills both slots with a pinned decoder item, feeds overflow/audio/dependent video in one USB read, and verifies continued audio parsing, IDR gating and safe replacement. Protocol tests verify split-packet and same-read timestamps; analyzer tests verify stage decomposition and reject invalid ordering. The frozen legacy backend integrity check remains clean.

The candidate was installed on the live dock while the user played. The manager, kernel, console binaries and queue capacities were unchanged. Hot client replacement needed two startup retries before framed USB traffic became usable; a second measurement activation also needed two retries. Startup is therefore a remaining handoff issue, not counted as a successful uninterrupted transition. The measurement environment was kept across retries and removed from systemd's next-start configuration after a real trace appeared. No further restart was needed to collect data.

The saved trace spans about 132.7 seconds. The steady window excludes the first 10 seconds after its first frame and covers **119.95 seconds / 3590 presented frames**, all direct **NV12**. The same worker PID remained alive through the window; the two startup restarts did not increase during it.

| Host interval | Mean, ms | p95, ms |
| --- | ---: | ---: |
| USB-tail read completion → submission | 8.160 | 11.833 |
| USB-tail read completion → reported vblank | 17.501 | 23.499 |
| Parser after USB completion | 0.043 | 0.131 |
| Enqueue/copy | 0.045 | 0.140 |
| Video queue | 0.057 | 0.051 |
| Decoder-ready callback | 7.937 | 11.380 |
| Renderer/submission | 0.064 | 0.108 |
| Submission → reported vblank | 9.340 | 16.301 |

The contributing-USB-read span averages 1.648 ms (p95 3.779 ms) and is separate from the tail-read-to-submission aggregate. These numbers depend on the current game/scene and host timing boundary; they are not a controlled comparison against the earlier 6.15 ms release run or an end-to-end latency measurement.

Remaining observations:

- One compressed-video overflow/drop with IDR recovery happened during startup. The cumulative ingress counters remained at one across the steady window; no new video session/reset was logged in that window.
- **Two ALSA underrun/write-error events** occurred during the steady window. Eliminating decoder backpressure does not eliminate all audio underruns.
- Presented rate was **29.917 fps**. There were **230 presentation intervals over 42 ms**; 144 match the analyzer's adjacent-short/regular-arrival correlation. This remains a cadence issue and does not establish its cause. Several longer gaps coincide with gaps already present at the host USB completion boundary.
- The prior client recorded a maximum reader wait on the decoder queue of 29.288 ms before replacement. It ran a different, much longer interval including menu transitions and build activity, so its error counts are not an A/B comparison.

Raw traces, fixed-window summaries, service logs and native test results are retained in `/home/vlplay/sysdvr/project-notes/opi-ingress-2026-12-09/`. Native source/build and the previous executable are retained in `/opt/sysdvr-211-ingress` on the dock. Trace column definitions and overload semantics are documented in `VIDEO-TIMING.md`.

## Local evidence and recovery

- Native source/build: `/opt/sysdvr-211-hardening` on `192.168.0.175`.
- Original running installation backup: `/root/sysdvr-211-before-hardening.tar.gz` on the dock.
- Build/test/deployment and rollback logs: `/opt/sysdvr-211-hardening/*.log`.
- Local run records: `/home/vlplay/sysdvr/project-notes/opi-hardening-2026-12-09/`.

## Follow-up: locating the 230 long display intervals

The same saved steady two-minute trace was reanalysed without restarting the
owner's game. The worker still had PID 12781 and NRestarts=2 on inspection.
An additional completed 9000-frame trace was copied for local evidence; its
startup section is excluded from the following counts.

For successive presented frames, the exact accounting identity is:

`display interval = USB-tail arrival interval + change in arrival-to-submission duration + change in submission-to-vblank wait`.

These are mutually exclusive **observed boundary categories**, not root-cause
labels. Presented arrivals omit frames not presented.

| Boundary of the long interval | Count |
| --- | ---: |
| Arrival and submission intervals both at most 42 ms; vblank interval about 50 ms | 187 |
| Arrival interval at most 42 ms, submission interval over 42 ms | 15 |
| Arrival interval already over 42 ms | 28 |
| Total | 230 |

All 202 arrival intervals in the first two categories were between 25 and 42 ms.
For example, one pair arrived 35.285 ms apart and was submitted 35.559 ms apart,
but its vblank marks were 50.000 ms apart: the second frame had to wait longer
for the refresh boundary. This does not require a missing source frame. The
maximum submission-to-vblank wait across the window was 16.895 ms, approximately
one 60 Hz refresh, with no evidence here of a persistent output backlog.
The interval histogram was 3130 around 33.33 ms, 229 around 16.67 ms, 219 around
50 ms, four around 66.67 ms, six around 83.33 ms and one around 100 ms.
227 of the 230 long intervals had consecutive source video sequence numbers;
three skipped one sequence each. Sequence continuity is not proof of regular
Switch capture or regular host USB delivery.

The 15 submission-expansion cases include changes in decoding/work duration;
the 28 late-arrival cases are already irregular before the decoder sees the
complete packet. Neither category proves a Switch clock drop. Source capture,
encoding, USB delivery and host scheduling remain inseparable without upstream
timestamps. The principal observed pattern is refresh quantization of a jittery
30 FPS stream on 60 Hz HDMI. No pacing wait or extra buffer was added: forcing
even cadence by holding frames would conflict with the latency requirement.
The analyzer now emits this decomposition and synthetic tests cover each boundary.

### Comparing 6.5 ms with the current approximately 8 ms

The 2.1.0 final minute measured **6.152 ms mean / 6.562 ms p95** from parser
callback receipt to HDMI submission. The current steady window is **8.160 ms
mean / 11.833 ms p95** from completion of the contributing tail USB read to
submission. Thus 6.5 ms was the old p95, not its mean. Recomputing the current
trace from callback entry gives **8.118 ms mean**; the earlier timing boundary
adds only **0.043 ms** and does not explain the approximately 1.97 ms difference
between means.

Current decoder-stage mean is 7.937 ms; the remaining stages from USB tail to
submission sum to about 0.223 ms. Consecutive 150-frame decoder averages range
from **6.224 to 9.429 ms** within the same steady run. The owner identifies the
old scene as static and this run as dynamic. Content-dependent H.264 decoding
cost is therefore a plausible explanation, consistent with this variation, but
there is no matched-scene old/new replay proving the entire difference is
content rather than a regression. The decoder safety changes inspect error
returns/bounds and add no deliberate normal-path waiting; ingress capacity and
ALSA buffers are unchanged. The current point sample was 1.416 GHz CPU and
62.999 C; it is not a clock/throttling history for the captured interval.

A controlled comparison requires identical recorded compressed input, same board
clocks/temperature/build settings and matching timestamp boundaries on both
versions. It was not run concurrently with the owner's game, since a second
hardware-decoder benchmark would contaminate playback and the measurement.
No claim of a measured latency improvement or a disproven regression is made.
Local detailed evidence: `project-notes/opi-ingress-2026-12-09/cadence-analysis.json`.


## NV12 cache and lazy GPU candidate

The cache holds up to 24 framebuffer imports (the current Cedrus pool has eight
capture buffers). Keys include DMA-buf `fstat` device/inode identity, decoder
owner/index, coded size and both strides. A duplicated DMA-buf fd prevents an
old allocation identity from being recycled while cached; it does **not** add a
decoder reuse lease. Cache hits avoid PRIME import, AddFB2 and GEM close.
One decoder lease remains attached to the current scanout, transferred only
after a successful blocking commit. Failure preserves the old scanout/lease.
Eviction never removes its framebuffer. Clear/reset/idle/fallback retire the
plane before dropping imports and duplicated fds, including test-only entries.
The existing decoder-reset path clears the sink before freeing the decoder.

GPU setup is deferred when an NV12 overlay candidate is available. The primary
KMS background and CPU-rendered waiting screen remain available. A rejected
NV12 commit, forced GPU mode or warning overlay initializes EGL/GBM/shaders in
the drawing thread. Normal GPU mode and unavailable-NV12 startup keep eager
GPU validation. Direct-mode notify readiness now means a compatible KMS overlay
candidate exists; only the first actual commit proves NV12 works. If both paths
fail the worker reports failure. The first fallback may take longer because GPU
initialization now happens there; no extra frame queue or pacing wait was added.
Once initialized, GPU resources remain for later fallbacks.

Host Release and ASan/UBSan pass all **15 CTest targets** (LeakSanitizer disabled
under ptrace). The cache test covers repeated reuse, same-fd/new-allocation,
layout changes, failed commit/clear, reset, bounded eviction around active
scanout and duplicated-fd cleanup. DRM tests additionally exercise direct
warmup/submission without GPU initialization, fallback initialization on commit
rejection and fail-closed behavior with GPU deliberately disabled. These use
mocked DRM calls, not a real plane; production playback, actual GPU fallback,
resource savings and latency benefit still need a separate live check.


Native arm64 Release also passes all **15 tests**. The new Frame Tap executable
was installed by atomic rename without restarting any service. At verification,
PID 12781 remained active, NRestarts=2, and `/proc/12781/exe` still matched the
previous binary (`4dc9f8b0433a1e8a74eef2d49c4374ed78a187b3577d0e468597f821c6982e5a`).
The installed file matches the new native build
(`fa488221ce50439a4b9da86b0012ba9654fcf9fa335e8f3c060c791e4beaf0f6`),
ready for the next normal worker start. The old executable is backed up at
`/opt/sysdvr-211-nv12-cache/previous-frame-tap-video`; build/tests and candidate
sources are in that separate directory. Waiting executable, settings and kernel
are unchanged. This installation is **not** a live validation of the optimizations.


## Live NV12 cache / lazy GPU follow-up

The owner authorized restarting the client during gameplay and subsequently
confirmed that the picture and sound were normal, without a green edge or hang.
The optimized binary was started as PID 18925 and matched the recorded
`fa488221...` native checksum. NRestarts stayed at 2 throughout the observed run;
no manager restart or kernel/settings change was required. A runtime-only trace
override was removed after actual frame output; its environment remains in the
current process until the next ordinary start. CSV tracing is bounded at 9000
presentations and closes automatically.

### Actual cache and GPU behavior

Before GPU use, the journal reported deferred GPU initialization and actual NV12
submission. There was no render-node fd. Two separated DRM debugfs snapshots
showed the same three NV12 framebuffer IDs (54, 57, 58), rather than new IDs on
every frame. The decoder owns eight capture allocations but this workload only
needed three cached imports. Switching to GPU retired all NV12 framebuffers;
switching back recreated the imports and resumed NV12 in the same process.
This is actual hardware lifecycle evidence, in addition to the mocked failure
and fd-reuse tests; it is not a forced live atomic-commit rejection test.

RSS before the first GPU initialization was **6252 KiB (6.11 MiB)**; after GPU
initialization **76840 KiB (75.04 MiB)**, a within-process increase of **68.93 MiB**.
After returning to NV12, RSS was 76888 KiB: GPU resources intentionally remain
ready for subsequent fallback. RSS is process resident memory, not total system
or CMA/scanout memory. The lazy-start savings apply before the first GPU use.

### First steady NV12 window

An eight-second prefix was excluded from the first trace, then 120 seconds of
vblank timestamps were selected (3590 presentations, first-to-last 119.966 s,
29.917 presented FPS). No video session restart or compressed-queue overflow
occurred in this selected window.

| Metric | Mean | Global p95 |
| --- | ---: | ---: |
| USB-tail read completion → HDMI submission | 6.303 ms | 6.986 ms |
| Decoder stage | 6.224 ms | 6.870 ms |
| Renderer entry → HDMI submission | 0.010 ms | 0.022 ms |
| USB-tail read completion → vblank | 17.818 ms | 20.513 ms |

There were 23 display intervals above 42 ms: 17 were already above 42 ms between
presented USB arrivals, five became long by submission, and one was long only
between vblank marks. Two emergency audio-timeline reanchors reported input
spans of 113.297 and 134.039 ms. No ALSA write error was recorded within this
window. This is not a zero-audio-recovery result.

Compared with the earlier changing-scene run, decode mean changed from 7.937 to
6.224 ms, while renderer-entry-to-submission changed from 0.064 to 0.010 ms.
These are different scenes and timing phases, not a controlled old/new A/B.
The full approximately 1.86 ms processing difference must not be credited to
framebuffer caching. The cache removes repeated import/AddFB/GEM-close work;
it does not accelerate H.264 decoding.

### GPU transition cost and final NV12 minute

SIGUSR2 selected GPU for approximately 21 seconds, then selected NV12 again.
GPU initialization and successful GPU/NV12 submissions were logged. The first
GPU frame took **250.056 ms** from USB-tail completion to submission
(**265.949 ms** to its reported vblank). During this transition ingress counters
rose to six overflow events, three pictures dropped while waiting for IDR and
three pending pictures replaced by IDR. One decoder session restart at IDR 4508
followed. These counters describe related recovery activity and must not be
summed as twelve lost frames. They remained unchanged after the transition.
This is a real one-time latency cost of lazy initialization, not an enlarged
steady-state buffer. The approximately 69 MiB saving is a tradeoff: warning
overlays or NV12 fallback can encounter this first-use pause too.

After returning to NV12 and excluding three seconds, a final 60-second selection
contained 1798 presentations over 59.967 s:

| Metric | Mean | Global p95 |
| --- | ---: | ---: |
| USB-tail completion → submission | 6.046 ms | 6.543 ms |
| Decoder stage | 5.997 ms | 6.427 ms |
| USB-tail completion → vblank | 13.629 ms | 15.270 ms |

There were 36 intervals above 42 ms, with no logged decode/DRM failure, session
restart, new video queue overflow, audio reanchor or ALSA write error inside the
selected minute. However, at monotonic **11191.673 s**, about two seconds after
that minute, an ALSA `-EPIPE` was logged. It belongs to the broader follow-up,
not to the selected minute's zero-error counts. Another audio timeline reanchor
occurred between the first measured window and the GPU transition. Rare audio
recovery and imperfect cadence remain open; neither optimization claims to fix
them. The current worker was left streaming in NV12 with GPU resources retained
after the deliberate transition test, PID and restart count unchanged.

Evidence is saved locally in `project-notes/opi-nv12-cache-2026-12-09/`:
`steady-two-minute-summary.json`, `final-minute-summary.json`, `gpu-phase-summary.json`,
raw stage traces, timestamped logs, DRM framebuffer snapshots, fd lists and
process memory snapshots. No controller-to-photon or acoustic latency was measured.


## Menu flicker regression and live rollback

After the live game validation, the owner exited to the console main menu and
reported severe flickering. The same PID 18925 was still running (no service
crash/restart). Logs showed a switch from 1920x1080 gameplay to 1280x720 menu
video at approximately 60 FPS, followed by repeated `video session` and Cedrus
allocation messages, often at IDRs only three sequence numbers apart. Ingress
counters reached 173 overflow events, 166 dropped dependent pictures and seven
pending pictures replaced by IDR. Eventually the trace also showed steady
720p60 periods; that does not excuse the severe transition failure.

The observed mechanism is a recovery feedback loop: full-queue handling drops
a reference-dependent picture and requests IDR; the worker then tears down the
sink/decoder on a sequence gap, and initialization can itself fill the short
queue again. This is evidence against accepting the nonblocking ingress change
as validated for menu/game lifecycle transitions. Earlier synthetic tests proved
memory safety/audio parsing during overflow, not that repeated recovery converges
under real 60 FPS traffic. The menu regression was missed by the game-only runs.

For immediate recovery, the executable saved before the ingress changes was
restored from `/opt/sysdvr-211-ingress/previous-frame-tap-video`, checksum
`d7566d665028d7f6a907d1c1a965277f2245bfd3712bd72228d1f2bdd9c816fa`.
This keeps the earlier reliability/UI fixes but temporarily removes stage timing,
nonblocking ingress, NV12 caching and lazy GPU initialization from the running
client. Saved NV12 preference, kernel and service configuration are unchanged.
The newly optimized executable and full failure journal were preserved in
`/opt/sysdvr-211-nv12-cache/` for reproduction.

The restarted stable worker became PID 22953 after two startup retries. The owner
retested the main menu and explicitly confirmed **the flicker disappeared**.
The board is left on this rollback, not on the optimized candidate. Local failure
evidence is `project-notes/opi-nv12-cache-2026-12-09/menu-flicker.log`.
A future fix must test repeated 1080p30 game ↔ 720p60 menu transitions and bounded
recovery without a decoder-teardown loop. No extra queue capacity or buffering
has been introduced as a workaround. Cache/lazy GPU should be revalidated only
with a stable recovery policy; they are not independently established as the
cause of this observed loop.


## Final release build and 60-second control — 2026-12-09

The owner selected release with the original short black game/HOME transition.
All picture-holding candidates (pinned NV12, independent NV12 copy, extra vblank,
RGB bridge, transparent priming and initial GPU frames) were rejected after live
visual artifacts and **are absent from the final source and installed binary**.
The owner had confirmed that the pre-ingress rollback removed the severe menu
flicker. The release restores that reference-preserving queue policy while
retaining the independently tested NV12 cache, lazy GPU, stage timing and earlier
reliability/UI/deployment fixes. This is not a claim that the black gap is fixed.

The final native Debian 13 arm64 package contains all three executables and a
runtime package list. SHA-256 verification, `fetch-binary.sh --stage-only` and
transactional `dock/deploy.sh` installation passed on the actual board, with saved
NV12 preference preserved and `/opt/sysdvr-dock-2.0.0/VERSION` reporting 2.1.1.
The packaged/installed/running Frame Tap executable matches SHA-256
`31ebab0a1b266dff7b63be95aea56602e38a4094aca440597caf4dacffcf4745`.
The trace override was removed after actual frame output. Current diagnostic
settings expire at the next ordinary client start; the trace itself is bounded.

After warm-up, an explicitly selected **60.000-second CLOCK_MONOTONIC window**
contained 1796 NV12 presentations; first-to-last span 59.983334 s, 29.925 presented
FPS. This is real 1080p30 on HDMI1080p60. No other build was running as a decoder
benchmark during the window.

| Stage / aggregate | Mean | Global p95 | Maximum |
| --- | ---: | ---: | ---: |
| Decoder call → decoded callback | 6.830 ms | 7.152 ms | 17.558 ms |
| USB tail read → HDMI submission | 6.938 ms | 7.273 ms | 17.927 ms |
| Renderer entry → submission | 0.011 ms | 0.021 ms | 0.054 ms |
| Submission → vblank | 10.153 ms | 12.237 ms | 15.933 ms |
| USB tail read → vblank | 17.090 ms | 18.958 ms | 25.733 ms |

There were **13 display intervals above 42 ms** and **one ALSA -EPIPE/underrun**
within the selected minute, at monotonic 1039.953927 s. These are included, not
hidden by a zero-error claim. No fatal decoder/DRM failure, worker restart or
video session reset occurred in the selected window. PID 8786 and NRestarts=2
remained unchanged; the two retries preceded warm-up and are the existing rapid
restart/framing limitation. Every traced presentation used NV12. Different scenes
and refresh phases prevent attributing the difference from older 6.15/8.16 ms
measurements to the cache alone. These are host-side boundaries, not capture-to-
photon or acoustic latency.

Final checks: **15/15 host Release, 15/15 ASan/UBSan, 15/15 native dock tests**,
five native frozen-runtime executable checks, the frozen SysDVR source/build-input
integrity guard, language-only update fixtures and `git diff --check` pass.
LeakSanitizer was disabled under ptrace; memory-leak freedom is not established.
The ingress regression test now verifies backpressure, unmodified pending/pinned
pictures, preserved IDR prefixes and shutdown cancellation; it no longer asserts
nonblocking audio parsing under a full queue. Kernel and Switch payloads are
unchanged, and renamed console assets were verified byte-identical to 2.1.0.

Local control evidence, raw CSV, selected-window CSV/JSON, monotonic journal,
process/fd/framebuffer snapshots and binary hashes are saved at
`project-notes/release-2.1.1/final-control/`. Failed transition experiments are
kept separately in `project-notes/opi-nv12-cache-2026-12-09/` for future work.


The owner retested the **final release composition** and explicitly confirmed
that game ↔ menu has only the original short black transition, without severe
flicker or colored flashes. The cache was confirmed by unchanged NV12 framebuffer
IDs 54/57/58 across the control window. RSS was 6232 → 6244 KiB and there was no
GPU render-node fd during that run, confirming lazy GPU initialization remained
in effect. These memory samples are descriptive, not a leak test. Release upload
jobs preserve preattached verified artifacts instead of silently replacing tested
native/unchanged console payloads with later CI rebuilds.
