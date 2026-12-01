# Frame Tap dock component — development

Isolated USB receiver for stock Switch Frame Tap v0.7.23
(`a024ac0eca1e22044744ed85fb7c2eb9ad5d34b4`). This is a hardware validation prototype, not a released video client. Existing SysDVR files and
its service are unchanged.

Build independently of the legacy ARM64-only project:

```
cmake -S dock -B build/dock
cmake --build build/dock
ctest --test-dir build/dock --output-on-failure
python3 dock/check-legacy.py
```

`frame-tap-probe --seconds 60 --record capture.sftr` receives USB packets
without claiming DRM, ALSA or LED resources. It requests an IDR using SFTK;
it does not advertise crop support. It sends SFTQ when leaving. A capture
path must not exist already. `--file capture.sftr` validates a recording.

Framing is explicitly little endian, bounded to 4 MiB per packet and
preserved across arbitrary reads and timeouts (including partially delivered
bytes). Unsupported/malformed headers terminate the session rather than
searching for magic inside PCM/H.264. Version 2 H.264, PCM48k stereo and status
packets are accepted; old experimental packed RGB transport is unsupported.
The size ceiling intentionally exceeds the upstream 0x220000 staging buffer.

Tests cover fragmented/coalesced headers and payloads, exact 512-byte payloads,
large IDRs, trailing audio, endian parsing, invalid versions, geometry, crop
and lengths. Real console capture and Cedrus compatibility are still required.

Protocol references: upstream `tools/raw-recv/raw-view.c` and
`tier4/applet-mitm/source/applet_mitm_nv.cpp`. New transport code is an independent
implementation under the repository license.

## Hardware validation on 2026-12-01

Stock v0.7.23 produced valid 1280x720 H.264 plus PCM on the Orange Pi.
A complete recording of 568 frames decoded successfully through Cedrus with
NV12 DMA-BUF export. A separate 30-second live HDMI test displayed 858 frames
using Panfrost GPU conversion; the user confirmed the image looked normal.
No performance comparison or end-to-end latency conclusion follows from this.

`frame-tap-decode capture.sftr` validates recorded H.264 without HDMI or sound.
`frame-tap-video [seconds]` is an initial live 720p prototype with a two-slot
video queue and separate ALSA worker. Stop the legacy service before using
DRM/ALSA, and restore it after the test. It does not manage services itself.
The diagnostic PCM queue fails visibly above 100ms rather than silently
building latency or discarding sound. This ceiling is not a target latency.
The current build accepts uncropped H.264 up to 1920x1088 storage, keeps visible
wire dimensions separate and crops padding in the GPU shader. It invalidates
imports and reopens Cedrus on a new session/geometry at IDR; this path still
needs real 1080p and HOME validation. It does not advertise SFTC: upstream
performs dynamic game crops itself. USB reconnect, audio timing policy and
automatic source selection remain to implement.
No A/V synchronization guarantee yet. Do not install it as an unattended service.

The Cedrus, DRM and supporting files in this directory originate from
sysdvr-lite v1.3.1. They are separate copies for this component; original sources
and the root build are unchanged. Future changes must preserve this isolation.

The first 60-second A/V test at 720p showed 1787 frames and received 1787 audio
packets, with zero ALSA underruns/write errors or PCM queue overflows. The user
reported no obvious sound or sync issue. Final ALSA delay was 46500us; that
snapshot is not an end-to-end A/V offset measurement. Dedicated timing and
longer stability tests are still required.

1080p is now confirmed with Persona 5 Royal in ReverseNX-RT Docked mode:
SFTR visible 1920x1080, Cedrus storage 1920x1088, GPU padding crop. Initial
1080p runs exposed a false PCM ceiling: the active packet was counted in full
after ALSA accepted part of it. Accounting now subtracts accepted bytes
immediately; a regression test covers partial submission and subsequent packets.
The 100ms software limit and original 50ms ALSA parameter remain unchanged.

When a newer access unit is queued, the worker decodes the older one for DPB
integrity but omits its obsolete presentation, allowing USB/audio to catch up.
A first clean 60s 1080p test decoded 1785 frames, displayed 1781, and received
1785 PCM packets with zero ALSA errors or queue overflows. This is a short
prototype validation, not a release or an end-to-end latency guarantee.

`frame-tap-probe --seconds 60 --timing audio.csv` stores up to 8192 PCM timing
samples in RAM and writes CSV after the session. `SFT_AUDIO_TIMING=audio.csv`
enables the same diagnostic on the live video client. Paths must not exist.
`tools/analyze_pcm_timing.py` summarizes cadence; these are packet-completion
arrival times, not console capture times or A/V offset.

The subsequent 120s 1080p control run decoded 3572 frames, displayed 3563,
and received 3572 PCM packets: zero ALSA underruns/write errors, software
queue overflows or decoder errors. Nine obsolete presentations were omitted.
PCM had no sequence discontinuities; the longest observed interarrival gap
was 60.760ms. This remains a limited test, not proof of universal stability.
These control runs preceded the optional Switch source/menu patches below.

## Current development checkpoint

Menu audio retention now requires an explicit source flag, negotiated using
SFTM. Only a tagged menu session can use the larger PCM reservoir. Tagged games
and stock/unknown sources retain the original low-latency budget. Source changes
cancel old writes and clear menu backlog before game audio. The new byte FIFO,
source-flag parser and generation accounting have passed sanitizer and ARM64
unit tests.

On firmware 22.5.0, the optional `source4` module has now passed a manual
Persona game -> HOME -> game check at 720p and at 1080p, with live menu
picture/sound and restored game audio. The user reports a pause during
handoff, without persistent lag after returning. The client log confirms
menu/game source changes and restoration of the original game PCM budget.
Profile-selection sounds required recording playerSelect's own applet mix,
rather than qlaunch's mix alone; the user confirmed these sounds with source2.

This is not yet a clean overall audio-stability result: the source4 mixed
transition run had 12 ALSA underruns/write errors, zero queue overflows and
`failed=0`. Steady game and transition errors must be evaluated separately.
Focus handling is based on the game's own AM focus query, matched to its PID;
it does not consume events or alter the answer returned to the game. Both
the profile-selection and focus handoff changes require an SFTM viewer.

A separate source4 120s steady-game 1080p run decoded 3578 frames and
displayed 3570 (eight obsolete presentations omitted), receiving 3578 PCM
packets. It completed with zero ALSA underruns/write errors, queue overflows
or client failure; no stale audio was discarded. This clean control does
not prove that every underrun in the mixed run occurred during handoff.

The source-only Switch patch and pinned build instructions are in `switch/`.
A separate CI workflow builds/tests this component and checks that every tracked
v1.3.1 file is unchanged. Test recordings and SDK/build dependencies are not
part of the repository.

The permanent USB source manager is now in `../dock/`; it selects the untouched
SysDVR service, the continuous Frame Tap client, or a static common waiting
screen. Frame Tap USB/HDMI replug, watchdog recovery and boot persistence have
passed physical tests; a real SysDVR console selection test was explicitly
deferred by the user. A brief console/black flash during worker handoff remains.

The optional Switch build now offers 720p30 / 720p60 / 1080p30 in the manager
and overlay and removes network streaming/discovery, online downloads/updating
and their settings. Protocol SFTR remains USB-compatible. Real HOME tests
confirmed about 30/60 FPS after profile changes; Persona1080 plus HOME return
also worked. The common waiting panel now keeps the apparent 720p text size
on a 1080p output; it is scaled only when the static screen changes.

Outstanding release work: broader menu/HOME and audio stability validation,
real SysDVR selection, public installer/update integration, comparative
latency/load and heavy-game tests, longer stability checks, user docs and
release packaging. Witcher3 audio is a separate deferred investigation.
