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

## Game audio in recording-restricted sections without AM patches

- **Status:** open; reported on 2026-12-01.
- **Symptom:** after disabling `atmosphere/exefs_patches/am` and rebooting,
  The Witcher 3 loads successfully, but audio is absent or severely intermittent.
- **Context:** the owner confirmed disabling these AM patches resolves the
  loading crash discussed above. Earlier successful audio checks used the AM
  patches and do not establish correct audio capture without them.
- **Cause:** under investigation. Keep the AM patches disabled; restoring
  them would reintroduce the observed loading crash.

Owner follow-up: Persona 5 Royal is affected too. Audio is normal in sections
where system video recording is allowed, but severely intermittent in sections
where it is blocked. This correlation was observed by the owner; the exact
capture limitation still requires investigation. Frame Tap uses system audio
recording services; it does not receive audio from the SysDVR sysmodule itself.

A targeted scheduling fix from upstream v0.7.24-beta2 is available in patch
0013: the audio readers run above filesystem workers without increasing
audio buffers. It is installed for testing on 2026-12-02; console validation
in recording-restricted scenes is pending. It does not remove AM restrictions.

The build8 listening test did not resolve the issue. Its Switch log shows
a direct audout fallback with 48 kHz/s16/six channels and later stereo outputs;
the final recorder receives approximately 1876 KiB per ten seconds. Patch
0015 fixes a confirmed frame-alignment error in direct multichannel reads,
and the owner subsequently confirmed clean Witcher main-menu and gameplay
sound. Audio still breaks up while loading; Persona needs a fresh retest.
The dock showed frequent timeline resets before playback stabilized, then
three 100–111 ms arrival gaps and approximately 57 seconds without new resets.
These are packet-arrival gaps, not end-to-end audio latency. The owner reports
full CPU load during loading, but CPU starvation and concurrent audio-output
selection have not yet been isolated.
