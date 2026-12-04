# Known issues — 2.0.0

## Firmware coverage

This project build has been tested **only on Switch firmware 22.5.0**.
Upstream compatibility statements or SDK build versions do not establish
validation of this modified build on other firmware.

## Menu ↔ game handoff pauses

Picture and sound may pause briefly while switching between a game and HOME
or another system window. Capture/encoding sessions and source selection
change during these handoffs. Output resumes automatically; this is an open
limitation, not a claim of seamless transitions.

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

- **Status:** investigating, reported 2026-12-04 on the 0.7.26 candidate.
- Launching Witcher 3 without the dock, connecting in HOME, then returning to
  the game can leave game audio missing even while video works. The owner
  also recalls a similar case in Persona 5 Royal's third semester.
- Retail audout sessions opened while no viewer is present currently bypass
  interception. Existing sessions cannot be intercepted retroactively; the affected
  boot log has no game audout opening/PCM feed whereas the previous working
  boot does. A candidate keeps the proxy available while Stream and Game audio
  are enabled, but reads PCM only during capture. Hardware retest and overhead
  checks are pending; other recorder/handoff causes are not ruled out.
