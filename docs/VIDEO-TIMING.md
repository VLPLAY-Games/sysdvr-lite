# Frame Tap ingress and host timing

The receiver keeps two compressed-video slots, including the item being decoded. There is no video prefill, added sleep, larger video queue or ALSA buffer change. The shared USB parser never waits on the decoder's condition variable.

When both slots are occupied, a non-key picture is discarded and a fresh key picture is requested using the existing console command. The valid queued prefix may finish, but subsequent dependent pictures are discarded until a key picture arrives. A key picture can replace unpinned queued items; it cannot overwrite the active decoder item. This preserves reference correctness and continued audio/status parsing under overload, at the cost of a visible video recovery pause if overload occurs. Counters distinguish overflow, discarded pictures and replacement by an IDR. This is not a guarantee of zero drops or uninterrupted video under sustained decoder overload.

`SYSDVR_LATENCY=1` enables per-stage summaries. `SYSDVR_VIDEO_TRACE=/tmp/example.csv` additionally captures at most 9000 presented frames. Trace data is buffered and flushed every 150 frames, then closed at the limit. With the installed PrivateTmp service, read it through `/proc/WORKER_PID/root/tmp/example.csv` from the host. Captures omit decoded pictures skipped before presentation and compressed pictures discarded on ingress.

All values below are host CLOCK_MONOTONIC nanoseconds. A USB timestamp is recorded immediately after the synchronous bulk-read call returns, including a timeout that returned partial data. Multiple packets ending in one read share its completion timestamp, even if earlier callbacks take time. A fragmented packet retains its first and final contributing read completion timestamps. These are not Switch capture/encoder timestamps, first-byte arrival timestamps or absolute USB wire latency.

The CSV has no header and retains the original first three columns:

| Column | Value |
| --- | --- |
| 1 | USB read completion containing the packet tail |
| 2 | HDMI submission timestamp |
| 3 | Reported vblank timestamp |
| 4 | First contributing USB read completion |
| 5 | Packet callback entry after assembly |
| 6 | Enqueued after payload copy |
| 7 | Selected by decoder thread |
| 8 | Decode call start after stream setup/reset |
| 9 | Decoded-frame callback entry, before rendering |
| 10 | Renderer entry (includes any subsequent prior-flip wait) |
| 11 | Console video sequence |
| 12 | Actual renderer: 1 GPU, 2 NV12 |

`python3 tools/analyze-frame-trace.py TRACE.csv` accepts both this format and historical three-column captures. The stage distributions distinguish contributing-read span, parser work/backlog within a read, enqueue/copy, queue residence, decoder preparation/reset, decode-to-frame callback, presenter queueing, render/submission and submission-to-vblank wait. The callback boundary excludes rendering from the decoder stage. The old “work” aggregate remains USB-tail-read completion to submission, including internal queueing; it is not pure decoding.

For GPU output, submission is recorded immediately before the page-flip ioctl. For direct NV12 it is immediately before the blocking atomic commit, after framebuffer preparation/test. Vblank remains the driver's page-flip event or the latest CRTC sequence timestamp queried after a successful NV12 commit; it is not a photodiode measurement or a new flip-specific atomic completion guarantee. Sound propagation, display panel scanout/processing and console capture/encode latency remain unmeasured.

### Long-interval accounting

The analyzer reports mutually exclusive boundaries for display intervals above
42 ms: already long at presented-frame USB arrival, becomes long by submission,
or both intervals at most 42 ms and longer only between vblank marks. For each
pair it emits the submission interval and changes in work and vblank-wait duration.
Their sum with the arrival interval equals the display interval. These categories
are timing observations, not attribution to Switch/USB/decoder faults. At 30 FPS
on 60 Hz HDMI, jitter across a refresh deadline can produce a 50 ms interval and
a nearby 16.67 ms interval without a lost source sequence or a 50 ms decode.
