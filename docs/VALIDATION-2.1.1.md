# Orange Pi 2.1.1 reliability candidate — 2026-12-09

This candidate implements audit items 1–4, 7 and 8 on `fix/2.1.1-waiting-screen`, alongside the previously prepared waiting-screen changes. It is not a published release.

## Changes

| Audit item | Result |
| --- | --- |
| 1: DRM failures | A failed modeset/page flip marks video failed without advancing the back buffer or clearing first-frame state. Initial NV12 setup also advances past the primary background buffer so later GPU fallback cannot draw into that scanned buffer. |
| 2: H.264 bounds | SPS/PPS IDs, narrow Exp-Golomb fields, frame-number/POC shifts, reference counts and coded geometry are checked before narrowing kernel controls. Empty/truncated headers fail safely. |
| 3: Cedrus completion | The V4L2 device is nonblocking. Request timeout/error returns before dequeuing; OUTPUT index/error flags and request reinitialization are checked. The existing 500 ms failure timeout is unchanged. |
| 4: Independent audio recovery | Missing/broken HDMI audio clears only the obsolete PCM generation. Fresh audio retries the output device; video continues. Reopening uses an in-place fade, with no added samples. |
| 7: Installation transaction | Both dock executables, the frozen SysDVR executable, units and service options are staged and restored together on failure. Notify readiness and a stable worker PID are required; a running manager alone is insufficient. |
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

## Deferred audit items

| Item | Remaining work | Priority |
| --- | --- | --- |
| 5 | Prevent waiting on the video queue from blocking the shared USB/audio reader, while preserving H.264 references and bounded buffering. | After instrumentation; requires live cadence/audio measurements. |
| 6 | Timestamp USB completion, packet assembly, queueing, decode and DRM/vblank separately so internal waiting is visible in measurements. | First next step before optimizing cadence. |
| 9 | Initialize EGL/GPU lazily when direct NV12 is usable, keeping fallback and overlays functional. | Optional startup/resource improvement; measure benefit. |
| 10 | Cache NV12 framebuffer imports per decoder buffer/generation, with correct lease lifetime and invalidation. | Optional optimization; profile before adopting. |

## Remaining live validation

The Switch was unavailable during this work. USB streaming, real HDMI audio loss/recovery during a game, actual NV12/GPU transitions and a fresh latency/cadence run still require a connected Switch. Passing replay/unit tests does not prove those live scenarios or demonstrate the absence of rare underruns.

The user identified the earlier console freeze as undervolting-related. These changes do not attribute that freeze to the dock.

## Local evidence and recovery

- Native source/build: `/opt/sysdvr-211-hardening` on `192.168.0.175`.
- Original running installation backup: `/root/sysdvr-211-before-hardening.tar.gz` on the dock.
- Build/test/deployment and rollback logs: `/opt/sysdvr-211-hardening/*.log`.
- Local run records: `/home/vlplay/sysdvr/project-notes/opi-hardening-2026-12-09/`.
