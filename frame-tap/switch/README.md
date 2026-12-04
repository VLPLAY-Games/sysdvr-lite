# Optional Switch module patch: explicit source metadata

Upstream: https://github.com/TomasUribe/switch-frame-tap
Base: v0.7.23, a024ac0eca1e22044744ed85fb7c2eb9ad5d34b4.
Upstream GPL-2.0 LICENSE and NOTICE apply. These are the sysdvr-lite 2.0.0 console patches,
based on upstream v0.7.23; they are not an upstream Frame Tap release. Patch 0001 alone adds only source metadata.

Base console build: **0.7.23-dock-usb-profile1**. Apply
0001 through 0021 in order. Patch 0005 adds the three capture profiles,
USB-only module/app/overlay and removes online extras/updating. See
`USB-ONLY-PROFILES.md` for behavior, migration and build/test details.
The individual source1/source2/source3/source4 descriptions below record
earlier implementation steps, not separate components to install together.

Apply `0001-explicit-source-metadata.patch` with `git apply` in a clean checkout
of the base. It adds the optional SFTM command, which asks for the two source
flags documented in `../SOURCE-METADATA.md`. Without that request the module
keeps the stock wire flags. SFTQ / viewer loss resets the request.
The diagnostic module version is `0.7.23-dock-source1`.

Build with the upstream `tier4/applet-mitm/build.sh` and a compatible SDK.
Versions used for the tested native build:

- Atmosphère 1.12.2, commit 4e3f37038d9e82dde7054897213ab32b2ecf651f;
- libnx b156b4774fb2df7b93402169509266da7547fc4c;
- devkitA64 GCC15.2.0;
- upstream `patch_libstrat.py` applied to the Atmosphère tree.

When building natively, install libnx into a local staging directory, including
its `external/bsd/include` headers. Set `DEVKITPRO`/`DEVKITA64` to the compiler
and `LIBNX` to that staging directory. Copy the module to
`Atmosphere/stratosphere/applet-mitm` as upstream build.sh does, then run
`make nx_release` there. Do not replace the console's Atmosphère or firmware.

Check the command extension on the host:

```
c++ -std=c++17 -I /path/to/patched-source/tier4/applet-mitm/source \
  frame-tap/switch/tests/source_message_test.cpp -o /tmp/sft-source-message-test
/tmp/sft-source-message-test
```

The dock must first be built with source-flag support. Back up the existing
Switch `0100000000000C20/exefs.nsp` before testing a new module. Preserve the
manager, donor and configuration. Runtime menu/game audio and compatibility
still require console validation; a successful build alone does not prove them.

## Player-selection audio

Apply `0002-player-select-menu-audio.patch` after patch 0001. During an
explicit UI capture session, and only for a viewer that negotiated SFTM,
the HOME recorder selects playerSelect (program 0100000000001007) when
that process exists, otherwise qlaunch. It checks for a process change
at most every 100 ms and reopens the existing recorder. No new thread,
PCM buffer, clock change or game audio-path change is introduced.

This is a targeted experiment, not general foreground-app tracking. It
still needs console validation, including return to HOME/game and
whether playerSelect's process lifetime matches its visible lifetime.
The diagnostic module version is `0.7.23-dock-source2`.

## Diagnostic focus observer (source3)

Patch `0003-observe-game-focus.patch` applies after 0002. It wraps the
retail game's common-state getter and logs changes returned by its own
GetCurrentFocusState request (cmd9). The original result/value is returned
to the game. No events are consumed, focus is not changed, and no polling
thread or capture-switch rule is added. Retail operation/performance mode
and resolution requests forward unchanged; existing synthetic docked
answers remain restricted to opted-in homebrew. Version source3. This
requires real console validation before using focus to switch sources.

## Focus-based HOME handoff experiment (source4)

Patch `0004-switch-ui-on-explicit-background.patch` applies after 0003.
It retains the last retail focus query as one atomic PID+state snapshot.
Only Background (3) for the exact application PID, with SFTM negotiated,
permits switching a game capture to UI without requiring a present stall.
The live selector ignores that background game's presents; the UI session
also ignores its background presents as a resume signal. A later InFocus
query permits its presents to resume game capture normally. Unknown PID,
no observed state, OutOfFocus (library applet) and stock viewers retain
upstream fallback behavior. No audio pipeline or clock changes.

Runtime evidence for source3 on firmware22.5.0: Persona PID143 reports
InFocus1 → Background3 on HOME → InFocus1 on return. Source4 still needs
real transition, recovery, other-game and compatibility validation.

Patch `0006-keep-display-off-across-sources.patch` retains backlight-off across game/HOME capture handoffs while USB remains configured and streaming is enabled; unplugging USB restores the backlight. Failed backlight calls are retried.

Patch `0007-home-menu-60fps.patch` gives UI capture sessions a 60 FPS cap. Game sessions retain the selected profile; no clock changes. Native HOME remains 720p.

### Capture and applet audio follow-up (patch 0008)

The test module extends separate-buffer discovery to the boundaries of device
mapping runs; a split or merged mapping must not silently exclude a real slot.
The temporal slot matcher still validates the candidates. Controllers and Settings
use their own recorder while present during UI capture. An Album capture uses its
explicit live process ID and carries menu source metadata. HOME/app recorder
submissions use 1024-byte buffers; game recorder buffers remain 4096 bytes.
Overlay snapshots are confirmed by a second read and published surfaces remain
pinned until the synchronous VIC job finishes. Console tests confirmed normal
Witcher 3 video, Controllers audio, reduced menu audio delay and artifact-free
Ultrahand navigation in the tested scenarios. These checks do not establish
compatibility with every game or exclude the open issues below.

Patch 0009 retries focus-observer registration after a transient service-session
limit, once PM confirms no application is running. Domain and pointer-buffer
safety checks remain mandatory. Release USB initialization no longer spends ten
seconds waiting for a cable before registering video/focus observers. Applications
that had opened their display before the module started still need a fresh launch.

Patch 0010 also treats explicit focus state 2 (LibraryApplet open) as a system UI
source. Patch 0011 rejects overlapping extra buffer-boundary candidates: an
interior address of the same buffer otherwise defeats the temporal matcher's
confidence margin. The regression fixture uses the observed 40 KiB alias from
The Witcher 3 and verifies that independent slots can be matched again. The Witcher 3 game/dialog/HOME return cycle was validated on the console.

Patch 0012 explicitly selects PhotoViewer audio when Album is displayed through
the shared UI source, in addition to the direct Album swapchain path. Album screenshot-navigation and saved-video sound were validated on the console.

The first-opening Ultrahand capture experiment was withdrawn after ghosting
and corruption during closing. See [known issues](../../docs/KNOWN-ISSUES.md).

### Audio-recorder scheduling backport (patch 0013)

Backported from upstream v0.7.24-beta2 (issue #95); the audio source is
unchanged in beta3 through beta7. The grc:d reader, final-output recorder
and HOME recorder run at the existing ServerThreadPriority (kernel priority
40) rather than the module base priority (49). This lets them service audio
buffers ahead of filesystem workers during game loading. Buffer sizes,
queueing targets, source selection, USB protocol and clocks are unchanged.
The beta3 viewer-side adaptive buffering change is not included.

Upstream report: https://github.com/TomasUribe/switch-frame-tap/issues/95
Upstream source: https://github.com/TomasUribe/switch-frame-tap/blob/v0.7.24-beta2/tier4/applet-mitm/source/applet_mitm_audio.cpp

This targets recorder starvation, not the AM recording restrictions themselves.
Validation without AM patches is required in The Witcher 3 and in both
recording-allowed and recording-blocked sections of Persona 5 Royal.

### USB stream volume (patch 0014)

The manager Stream page and overlay Game sound section provide **Stream volume**,
0–100% in 5% steps (default 100). In the overlay use Left to decrease and
Right/A to increase. `stream_volume` is persisted in config.ini; IPC command 5
applies it live without ReloadConfig or restarting capture. At 0% the USB
stream carries silence; the console speakers and system recording gain are
unchanged. Attenuation runs in-place on signed 16-bit PCM as the existing
USB audio ring is drained. 100% skips the sample loop entirely. No extra
buffer, packet, sleep or queueing delay is introduced; processing overhead
on the console has not been measured. No amplification above the source
level is supported. This does not fix the recording-restricted audio issue.

### Multichannel audout frame alignment (patch 0015)

The direct audout fallback now reads only whole interleaved s16 audio frames.
The old fixed 4096-byte stride split six-channel frames (12 bytes), discarded
the partial frame and restarted the next chunk at the wrong channel. Reads
are now 4092 bytes for six channels, still 4096 for stereo. Trailing incomplete
frames are ignored without an accumulation buffer. The wrapper also checks
48 kHz/s16, channel count and the descriptor address/range before copying;
unsupported streams continue forwarding to the system untouched. Mono
duplication and first-two-channel extraction remain as before; this is not
a surround downmix or a fix for arbitration between concurrent audio outputs.
A synthetic multichannel boundary regression test passes for channels 1–8.
Witcher main-menu and gameplay audio were confirmed clean; the additional
loading fixes below were validated without AM DVR patches.


### Concurrent output mixing and loading audio (patches 0016–0018)

Concurrent `audout` objects now add signed 16-bit samples on a shared sample
clock in the existing 64 KiB ring instead of concatenating their durations.
The consumer shares the existing producer lock so it cannot copy partially
mixed samples. Source changes and idle epochs reset the cursors; already
exported samples are not replayed. There is no extra PCM queue, prefill,
resampling or fixed wait. Channel index 2 of six-channel output, identified
as Witcher loading narration in an isolated recording, is folded equally
into stereo at -3 dB with saturation. Other multichannel layouts keep the
previous mapping; this is not a complete surround renderer.

`AudioOutBuffer.next` and `data_offset` are unused fields and may contain
uninitialized values in retail games. Read from `buffer`, while validating
the allocation size, copy limit and end-address overflow. Treating the unused
offset as an address adjustment caused intermittent missing/choppy audio.
Witcher pre-menu audio, loading narration and gameplay were confirmed clean
on firmware 22.5.0 with AM DVR patches disabled. The owner also confirmed Persona 5 Royal, including the third semester,
without observed problems. Host fixtures cover mixing, clipping,
frame boundaries and the observed descriptor allocations.

### Bounded transaction logging (patch 0019)

Binder command 17 previously logged every frame because an untracked command
had count zero and always matched the first-three condition. Counters now
cover 32 commands; untracked commands only use the normal global heartbeat.
Detailed temporary audio counters, played/queued queries, raw diagnostic
transport and enlarged log buffers are excluded from this patch series.

Clean-module hardware measurements and test limits: [audio validation](../../docs/AUDIO-VALIDATION.md).

Release coverage: this modified build was tested **only on firmware 22.5.0**.
Menu/game handoffs can pause briefly and Ultrahand may need a second initial
opening. [Known issues](../../docs/KNOWN-ISSUES.md).

### Changes after the published 2.0.0 package

The current source series contains **21 patches**. Patches 0020 and 0021 add
MyPage audio and skip unnecessary settling on size-only restarts respectively.
Both were tested on Switch Lite, HOS 22.5.0. The published 2.0.0 archives
remain the original 19-patch build; these additions require rebuilding the module.
Other menu/game handoff pauses remain possible.
