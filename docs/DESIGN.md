# Design notes

The protocol/decoder/display/synchronization sections below describe the
preserved SysDVR 1.3.1 backend. Version 2.0.0 adds the separate Frame Tap
backend described at the end; its audio/transport policy is independent.

## Protocol (checked against the SysDVR source, not only protocol.md)

- Packet header, 18 bytes little endian: magic `CCCCCCCC`, size u32, timestamp u64 (microseconds), flags u8, replay slot u8. Flags: bit0 video, bit1 audio, bit2 data, bit3 replay, bit4 multi-NAL, bit5 error. Maximum payload `0x54000`.
- USB: VID `18D1` / PID `4EE0`, bulk endpoints, one multiplexed stream, bulk reads are accumulated and parsed by the 18-byte logical header. A read may contain multiple packets or part of a packet; lengths divisible by the endpoint maximum packet size do not terminate a host read. `usb_stream.h` preserves trailing bytes and incomplete packets, including data returned with a timeout. Complete buffered packets are delivered without another USB read. (The TCP bridge of the sysmodule is not supported by this client.)
- Handshake: the console sends `SysDVR|NN\0` (10 bytes), the client answers with a 16-byte request (`AAAAAAAA`, version, MetaFlags, VideoFlags, AudioBatching, FeatureFlags, 6 reserved), the console replies with a u32 result (6 = OK; 72 bytes for protocol 03).
- Video is Annex-B H.264, 1280x720@30, with SPS/PPS injected by the console. NAL replay is not enabled.

## Architecture

```
transport (usb | test file) -> reader thread -> pqueue (drop oldest) -> decode thread -> sink
                                          -> pqueue               -> audio thread (ALSA)
```

- `transport.h` hides the channel; `proto.c` is plain (de)serialization.
- `decoder.h` is the backend interface (`null`, `ffmpeg`, `v4l2`). A frame may carry a dmabuf fd for zero-copy output.
- `sink.h`: `null` (FPS), `file` (raw frames), `drm` (KMS + EGL).
- The video queue is small (8 packets). When it overflows, the oldest packets are dropped and the decoder skips everything until the next IDR picture, because a dropped P-frame corrupts the rest of the GOP. Startup also waits for the first IDR to avoid decoding with missing reference pictures.

## Native Cedrus decoder (`decoder_v4l2.c`, `h264_parse.c`)

Facts established from the 6.18 kernel sources and by experiment:

- Cedrus is slice based with `START_CODE_NONE`: every slice NAL goes to its own OUTPUT buffer, **with** the NAL header byte and **without** `00 00 01`. Multi-slice frames use `V4L2_BUF_FLAG_M2M_HOLD_CAPTURE_BUF` on all but the last slice.
- Per slice a media request carries SPS, PPS, scaling matrix, decode params, slice params and (when needed) prediction weights.
- `header_bit_size` = 8 (NAL header) + slice header bits in the RBSP (emulation prevention bytes excluded).
- DPB entries are matched by `reference_ts`, the OUTPUT buffer timestamp in nanoseconds; every frame gets a unique one.
- CAPTURE offers NV12, tiled and AFBC formats. NV12 is used; the buffers are exported as dmabuf for the GPU.
- Reference handling is a sliding window with P-frame list reordering; B-frames, MMCO and field pictures are rejected with an explicit error.
- Verified bit-exact against libavcodec on CABAC streams with weighted prediction, with 1 and 4 slices per frame.

## Display path (`sink_drm.c`)

The mainline display engine of the H618 has only RGB planes. The decoder's NV12 dmabuf is imported as an `EGL_LINUX_DMA_BUF_EXT` image, sampled through `GL_OES_EGL_image_external` (BT.709, narrow range) and rendered into one of two dumb buffers that are shared with the GPU through dmabuf and flipped with the page-flip ioctl. The EGL context is created lazily in the drawing thread because contexts are per-thread. When the stream is lost the reader thread calls `sink->idle()`: the console framebuffer saved at start is restored with `drmModeSetCrtc` and DRM master is dropped (a userspace master blocks the kernel console from drawing), so the terminal comes back. `sink->resume()` takes the display again when the next video packet arrives. A mutex orders these calls against `show()` running in the decode thread. If the GPU path cannot be initialised, frames are converted on the CPU (reading uncached decoder memory is slow, so the frame is copied once first).

## Ideas

- End-to-end latency measurement.
- Support for more decoder features (B-frames, MMCO) if some game needs them.

## Audio/video synchronization

Packets carry timestamps (microseconds) taken from the same console clock for both streams. Video is presented as soon as it is decoded, never delayed. The audio thread computes the console timestamp of the sample that is audible right now (`packet.ts - ALSA delay`) and compares it with the timestamp of the frame last handed to the display. A skew within [-120 ms, +40 ms] is left alone, beyond that audio packets are skipped (audio late) or silence is inserted (audio early). Audio is naturally a little late because the console sends it in batches; measured on a real console the best setting is `--audio-batching 1` (average skew about -20 ms, no corrections needed), 0 and 3 were worse (-80 ms and -108 ms).

## Console stream properties

Measured with `SYSDVR_H264_INFO=1`: High profile, level 3.2, 1 reference frame, POC type 2, CABAC with 8x8 transform, no weighted prediction, one slice per picture, IDR every 30 pictures, no B-frames, no MMCO, no reordering commands. The hardware decoder therefore needs none of the features it rejects.

## Waiting screens and HDMI audio

DRM waiting screens are cached static framebuffers, drawn on state changes in the selected `SYSDVR_LANGUAGE` (`en` by default, or `ru`). The video and audio status panel is aligned with the heading; technical details stay in the footer. The active connector EDID is checked for stereo LPCM 48 kHz / 16 bit. An unsupported/unknown capability or unavailable output appears persistently while waiting, and as an eight-second card over a new video stream. This is advertised format support, not speaker detection or a volume check. Explicit non-HDMI audio outputs and disabled audio/offline replay suppress HDMI warnings.

The audio sync guard tracks expected packet end timestamps. A discontinuity over 2 ms or an unavailable ALSA clock suppresses correction for that packet, without changing PCM or timestamps. The next contiguous packet can synchronize normally. ALSA buffer size and the default batching/offset are unchanged in 1.3.0.

A new console hello is reported separately from USB device loss. If it follows game inactivity, the reader preserves the game-waiting state while reopening the session; video resume clears it. Other read errors, display loss or a failed reopen return to console-waiting. This avoids flashing the disconnected-console screen after HOME without changing the Switch module or stream timing.


## Version 2.0.0: Frame Tap and worker coordination

The manager detects the USB protocol and selects one systemd-owned worker.
Frame Tap uses SFTR v2, Cedrus request decoding, NV12 DMA-BUF GPU conversion
and direct KMS output; it does not use the legacy CPU conversion fallback.
A static localized waiting worker owns the display when no stream is active.
See [services and handoffs](../dock/README.md) and
[Frame Tap protocol/source metadata](../frame-tap/SOURCE-METADATA.md).

The current Switch source applies one integration patch to upstream v0.7.26; the refreshed 2.0.0 Switch package and 2.1.0 use the v0.7.26 build. Its USB-only
profiles are 720p30/720p60/1080p30; HOME uses a separate native720p60 cap.
Direct fallback audio uses whole-frame reads and bounds on sample allocations,
ignores unused descriptor fields, mixes concurrent sources in the existing
ring and includes the observed narrator channel in stereo. USB volume is
0–100% in 5% steps, without changing console speaker volume.

This project build was tested only on firmware22.5.0. The Witcher3 and Persona5
Royal including the third semester were checked without observed problems.
Menu/game handoffs can pause; after a Switch reboot, Ultrahand may need one open/close cycle before capture works normally.
See [known issues](KNOWN-ISSUES.md) and [measured validation](AUDIO-VALIDATION.md).


## Version 2.1.0: optional H618 direct scanout

Frame Tap can retain a decoded NV12 buffer until an atomic overlay commit
retires it, avoiding GPU color conversion/copy on the supported exp3 kernel.
Unsupported capabilities retain GPU output. The frozen SysDVR path is unchanged.
Renderer preferences live in /etc/default/sysdvr-dock; the internal 2.0.0
installation path stays stable while VERSION reports 2.1.0. Kernel installation
is explicit and separate from ordinary client deployment, with userspace
confirmation/rollback. See [current validation](VALIDATION-2026-12-08.md) and
[installation](INSTALL-UPDATE-2.1.0.md) for timing and recovery boundaries.
