# Frame Tap audio fix validation — 2026-12-02

Hardware: Orange Pi Zero 2W, firmware 22.5.0 / Atmosphère 1.11.2 on Switch,
Witcher 3 at 1280×720 / 30 FPS; HDMI output 1920×1080 / 60 Hz.
AM DVR patches were disabled. SysDVR 1.3.1 was not changed or reinstalled.

## Audio correction

The failed run showed valid sample allocations with uninitialized unused
`AudioOutBuffer.data_offset` values (including UINT64_MAX). All 94 narrator
buffers per two-second window were rejected in that run. Reading the sample
allocation base with size/overflow bounds fixed this. Captured six-channel
sample index 2 contained narration; folding it into stereo preserves the voice.
Concurrent outputs mix in the existing ring instead of concatenating durations.

The owner confirmed clean pre-menu audio, loading narration and gameplay on
the corrected diagnostic build. Its successful log had zero rejected
allocation descriptors and zero late bytes on the narrator output in 12
reported windows. This does not mean every source had zero late samples.

The installed clean module applies patches 0001–0019, size **437020 bytes**,
SHA256 `fb6e6094787c9afbc13cbdb0e5f755ed263fad088b6c07711e889c8d7f1b7793`.
It excludes temporary audio counters, PCM capture transport, channel scans,
played/queued IPC queries and expanded logs. Deferred logging is back to 8 KiB;
the Binder logging frequency bug is fixed. No new PCM queue or fixed wait.

## Clean-module dock measurement

A stable 60-second packet-arrival window contained 1798 presented frames.
One client PID remained running; no audio reanchor messages occurred inside
that window. The instrumented client was restored to the ordinary binary
and its temporary systemd override was removed afterwards.

| Dock metric | Mean | p95 | Maximum |
|---|---:|---:|---:|
| Complete packet → decoded frame | 4.170 ms | 4.568 ms | 12.824 ms |
| Complete packet → flip submission | 10.602 ms | 11.146 ms | 19.571 ms |
| Flip submission → vblank | 8.466 ms | 10.811 ms | 16.311 ms |
| Complete packet → vblank | **19.069 ms** | **20.594 ms** | **30.233 ms** |

Process CPU: **9.80% of one core**. CMA: 128 MiB total, minimum free **77.70 MiB**.
The measured client's entire lifetime (including warmup) ended with zero ALSA
underruns, zero audio write errors, zero audio queue overflows and failed=0.
It decoded 2129 frames, showed 2125 and skipped four obsolete presentations.
Its seven audio reanchors occurred before the measured minute, during startup;
these are not zero for the whole session. Host-client restart synchronization
still required existing automatic retries before stable measurement.

The earlier Frame Tap 720p30 run averaged 15.068 ms packet→vblank and 5.09%
of one CPU core. The saved SysDVR 1.3.1 run averaged 18.270 ms, with a different
720p HDMI mode. These are different scenes/encoders/display phases, not a
controlled before/after comparison or proof of a regression caused by the fix.
The measurements exclude Switch capture/encoding, earlier USB transfer and
monitor processing. Audio end-to-end latency and Switch CPU overhead were not
measured. 1080p and longer soak tests were not repeated in this timed run. The owner
subsequently confirmed Persona 5 Royal, including the third semester, without
observed problems. This project build was tested only on firmware 22.5.0.

## Reproducibility checks

All 19 patches apply to pinned upstream v0.7.23 and reproduce the built module
source. Native nx_release succeeds. Host fixtures cover interleaved frame
boundaries, concurrent mixing, saturation, center folding and allocation bounds;
ASan/UBSan pass. Dock protocol/PCM tests and the frozen SysDVR check pass.
Local LeakSanitizer was disabled because the execution environment uses ptrace.
