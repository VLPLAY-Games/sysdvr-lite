# Frame Tap USB Dock — sysdvr-lite 2.1.0

Pinned upstream: TomasUribe/switch-frame-tap v0.7.26,
`68767a9d84b3bba373643bca807a6cdac2defa20`, GPL-2.0.
Apply only `0001-usb-dock-integration.patch`. Do not apply the old v0.7.23 series. This is a dock-specific Switch
module/app/overlay build, not an upstream Frame Tap release.

## Profiles

| `stream_profile` | Maximum output | Maximum capture rate |
| --- | --- | --- |
| `720p30` | 1280 x 720 | 30 FPS |
| `720p60` | 1280 x 720 | 60 FPS |
| `1080p30` | 1920 x 1080 | 30 FPS |

Default: `1080p30`. A legacy configuration with `max_resolution=720`
migrates to `720p30`; otherwise the default is used. A valid profile takes
precedence over the legacy resolution key. Unknown profiles safely fall
back to that resolution/default. The manager and overlay write the same
profile; `max_resolution` is kept consistent for compatibility. Other
overlay setting changes preserve the selected profile.

Choose **Stream profile** in the manager's picture settings or press A on
the same overlay row. The existing reload command restarts the capture
session with a fresh IDR. A brief picture/audio handoff pause is expected.
The selected profile limits game capture; HOME/system UI has a separate 720p60 cap. 30-FPS games stay 30 FPS
in a 60-FPS profile. 1080p output requires a suitable game render mode;
the profile does not enable ReverseNX, upscale 720p, or change clocks.
The existing optional memory-boost setting is not enabled by a profile.

The pacer runs before frame reads, VIC conversion and NVENC submission.
It uses absolute monotonic deadlines with rational 30/60-Hz periods and
skips expired time slots. While waiting, it collects/sends an already-ready
previous encode. The latest suitable completed present is selected by the
existing fence-aware capture path, preserving GPU ordering. Audio capture
continues in its original producer thread and is sent with collected frames.
The existing ring size, packet format and playback buffers are retained. The upstream audio implementation mixes concurrent direct outputs, preserves multichannel frame alignment and the narration channel, and ignores unused descriptor offsets. Stream volume is 0–100% in steps of 5 and applies only to USB audio.
USB keyframe cadence remains a separate frames-between-IDRs setting.

## Removed network features

- TCP streaming and UDP discovery; network sender/listener threads/buffers.
- Network rate adaptation and wired/Wi-Fi keyframe selection.
- IP lookup/display and the connection-mode selector.
- Network/webcam transport configuration; this build always uses SFTR USB.
- Online extras downloads, GitHub updater and beta-update preference.
- Manager curl/minizip/jansson dependencies; module bsd:u/nifm:u permissions.

Removed keys `connection`, `network`, `usb_mode`, `update_betas` cannot
activate another transport. The app omits them on save; overlay saves
remove obsolete keys while preserving unrelated settings. Installed
third-party tools are not removed. Existing USB viewer input, screenshots,
manual ReverseNX integration, HOME capture and overlay capture remain.
The unrelated original SysDVR 1.3.1 component is unchanged.

No desktop/network viewer is shipped by this dock project. Upstream source
history and system-process names such as `bsdsockets` in diagnostic tables
are not a network transport. The board's administration network/SSH is
unaffected.

## Build / checks

Build the module as described in `README.md`. Build the manager/overlay
with devkitA64/libnx/portlibs; overlay also needs libtesla (development
build pinned to `f766e9b607a05e9756843cbd62b3bfb98be1646c`).
Do not install or replace the console's Atmosphere from the build SDK.

Host tests compile the actual profile/INI/GOP policy, including ten-minute
fractional deadline accuracy, late-slot skipping, legacy migration,
USB-only transport despite obsolete network keys, and overlay persistence.
Real-console tests are required beyond those tests. Profile rate readings
are stream FPS, not game FPS or end-to-end latency. Binary size reductions
are not measurements of runtime memory savings.

HOME and system UI capture use a separate 60 FPS cap. Game sessions reload the selected profile cap; returning from HOME does not promote a 30 FPS game profile to 60. Native HOME is 720p. Screen-off persists across capture-session transitions while an SFTM dock receiver is active. SFTQ (including HDMI disconnection on the dock) restores the panel; the owner confirmed reconnect and panel-wake behavior.


## Release validation and known limits

Release 2.1.0 uses one integration patch on upstream v0.7.26 and the tested console binaries from the 2026-12-04 refresh. Original patch series remain in Git history. Preserve config.ini and reboot after changing console files; never enable SysDVR and Frame Tap USB together. An already refreshed v0.7.26 package does not need a binary update for the 2.1.0 dock changes.

Checked only on Switch Lite / HOS **22.5.0**. Owner checks include Witcher loading/narration/gameplay, Persona 5 Royal 1080p30 (and third-semester checks in the earlier release), HOME720p60, Controllers/Album/MyPage audio, late attach in HOME, USB/HDMI reconnection and panel wake. A five-minute Persona1080p30 run had no audio/video errors. Game720p60 coverage remains limited; HOME60 is not evidence of 60 unique game frames.

Menu/game handoffs can pause. After a Switch reboot, Ultrahand can require one initial open/close before subsequent openings work. Rare dock audio underruns and uneven NV12 presentation are documented in [known issues](../../docs/KNOWN-ISSUES.md) and [latest validation](../../docs/VALIDATION-2026-12-08.md). No console-side IPC overhead or full end-to-end latency claim is made.
