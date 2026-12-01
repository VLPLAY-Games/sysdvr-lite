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

## The Witcher 3 exited during loading

- **Status:** reported on 2026-12-01; cause not established.
- **Affected path:** Frame Tap, game profile 720p30.
- **Evidence:** the game disappeared from PM at 154.754 seconds after boot.
  Capture had matched both video buffers and reported no encoding errors or
  debug exceptions before termination. The dock returned to HOME capture.
- **Missing evidence:** no new Atmosphère crash report for this incident was
  present on the SD card; the latest Witcher report there is from 2026-10-20.
  This does not establish whether Frame Tap, the game or another component
  caused the exit.
