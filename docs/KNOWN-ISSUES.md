# Known issues — 2.1.1

## Firmware coverage

This project build has been tested **only on Switch firmware 22.5.0**.
Upstream compatibility statements or SDK build versions do not establish
validation of this modified build on other firmware.

## Menu ↔ game handoff pauses

Picture and sound may pause briefly while switching between a game and HOME
or another system window. Capture/encoding sessions and source selection
change during these handoffs. A short black interval (about 0.2–0.3 seconds in the owner's observation) is retained in 2.1.1. Attempts to hold NV12/RGB transition frames produced transient artifacts and were excluded. Output resumes automatically; seamless transitions are not claimed.

## Fast host-client restarts

Rapid dock-client restarts can require automatic retries to regain SFTR
framing. Normal steady streaming is separate from this startup limitation.


## Ultrahand first opening after a Switch reboot

- **Status:** open; deferred by the project owner on 2026-12-01.
- **Affected path:** Frame Tap capture of Ultrahand/Tesla overlays.
- **Symptom (owner clarification, 2026-12-04):** this occurs only after a
  Switch reboot. The first Ultrahand opening may not appear on HDMI. After
  one open/close cycle, subsequent openings work normally for the rest of
  that boot session; it is not reported on every game launch.
- **Cause under investigation:** an overlay display session created before
  Frame Tap starts bypasses interception of its presentation events.
- **Workaround:** after each Switch reboot, open and close Ultrahand once,
  then open it again when needed.

The experimental buffer-content detection was reverted: it could leave a frozen
overlay after closing and produce corrupted pixels. It is not part of the
current source or installed Switch module. The validated Witcher 3 video,
system-dialog transitions, Controllers/Album audio and menu audio latency fixes
are retained.

## The Witcher 3 loading crash with AM patches

- **Status:** resolved in the owner's test by disabling the AM DVR patches.
- Loading continued to fail with Frame Tap and SysDVR removed, at stock clocks
  and after reinstalling the game. Removing `atmosphere/exefs_patches/am` and
  rebooting allowed the game to load.
- Keep these patches disabled. The exact failing AM operation, including
  whether video-buffer reservation causes the crash, is not established.

## Game audio without AM DVR patches

- **Witcher 3 status:** fixed in the owner's loading/menu/gameplay retest on
  2026-12-02, with AM DVR patches disabled.
- Whole-frame reads preserve six-channel alignment. Concurrent direct audio
  outputs are mixed instead of concatenated; the observed narration channel
  is included in stereo. Unused descriptor fields no longer reject valid PCM.
- The previous intermittent narration depended on uninitialized `data_offset`
  values: in one recorded run all narrator buffers were rejected. Correcting
  this also removed the audible loading glitches in the owner's retest.
- **Persona 5 Royal:** the owner also confirmed no observed problems, including
  the third semester. These checks do not establish compatibility with every
  title, recording restriction, audio layout or longer session.
- Keep AM DVR patches disabled; the loading crash described above is separate.
  Frame Tap captures audio itself, not from the SysDVR sysmodule.

## Game audio after connecting to an already running game

The owner confirmed restored audio with the v0.7.26 integration: retail audout interception remains available while Stream and Game audio are enabled before receiver connection. PCM reads remain capture-gated. This adds forwarding IPC without a viewer; Switch-side overhead is unmeasured and compatibility with all titles is not established.

## NV12 presentation cadence and rare audio underruns

Direct NV12 is opt-in and specific to the tested Orange Pi H618 kernel. The final 1080p30 minute measured 6.152 ms average dock processing, with six 66.67 ms display intervals and zero error counters. A separate 90-second run showed many 50/16.7 ms cadence pairs as arrival timing crosses 60 Hz refresh boundaries. Longer upstream delivery gaps also remain. No extra pacing wait or playback buffering is enabled.

One ALSA EPIPE/underrun occurred after the final minute in normal service; earlier ten-minute testing also saw rare recoveries. Short clean tests do not establish that this is fixed. Buffer size remains 50 ms. [Full report](VALIDATION-2026-12-08.md).

## Kernel installation and recovery scope

The optional exp3 installer only accepts the tested Armbian Orange Pi Zero 2W / 6.18.57 baseline and preserved stock DTB/files. It passed reinstall, updater, boot/confirm and accelerated userspace timer rollback on an existing exp3 system. Fresh-OS stock-to-custom migration is untested. The rollback timer cannot rescue a kernel failing before systemd; physical microSD recovery is required. Ordinary updates do not install the kernel. Intermittent network/SSH loss was observed even while the game remained visible; its cause is not established.
