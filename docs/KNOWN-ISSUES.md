# Known issues

## Ultrahand may require a second opening

- **Status:** open; deferred by the project owner on 2026-12-01.
- **Affected path:** Frame Tap capture of Ultrahand/Tesla overlays.
- **Symptom:** after launching a game, the first overlay opening may not appear
  on HDMI. Closing and reopening it usually restores capture; later openings
  work normally.
- **Cause under investigation:** an overlay display session created before
  Frame Tap starts bypasses interception of its presentation events.
- **Workaround:** close and reopen the overlay, or switch to another overlay
  and back.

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
- **Still to validate:** Persona 5 Royal sections where recording is blocked,
  other titles and longer sessions. The Witcher result does not establish
  compatibility with every recording restriction or audio layout.
- Keep AM DVR patches disabled; the loading crash described above is separate.
  Frame Tap captures audio itself, not from the SysDVR sysmodule.
