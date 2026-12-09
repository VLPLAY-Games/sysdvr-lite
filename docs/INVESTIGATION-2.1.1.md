# 2.1.1 waiting screen and disconnect investigation — 2026-12-08

## UI changes

The shared Frame Tap / idle screen removes the redundant source footer. The subsequent UI update places the version in the bottom-right corner and shows active HDMI timing plus EDID availability. Hardware decoding gains ` + NV12` when that renderer is selected. The live receiver suppresses this suffix after direct scanout initialization fails. The idle service loads `/etc/default/sysdvr-dock`, so it displays the saved mode before a stream arrives. This is a selected-mode indication while idle, not proof that a future stream will support direct scanout.

The initial UI-only candidate did not change console binaries, kernel, buffering or playback timing. The subsequent host reliability fixes are documented in `VALIDATION-2.1.1.md`. The legacy SysDVR 1.3.1 backend stays unchanged.

## Evidence from the dock

Read-only collection from 192.168.0.175 after the reported reboot: journal boot IDs, full boots -2 / -1 / current, `/var/log/syslog` and `/var/log.hdd/syslog`. Raw copies are retained outside Git in `/home/vlplay/sysdvr/project-notes/release-2.1.1/`.

The last retained streaming session is boot `cfef74fd036446b19b94f1171c13e4a1`:

- 05:20:20 UTC: one ALSA `-32 (Broken pipe)` recovery event. Video continues near 30 FPS for over two more minutes.
- 05:22:59 UTC: decoded 301 / submitted 301 over 10.033 seconds.
- 05:23:00.177 UTC: console sends status 2 (game not on screen).
- 05:23:00.224 UTC: kernel reports USB disconnect; receiver subsequently reports `LIBUSB_ERROR_NO_DEVICE`.
- Receiver exit: 5725 decoded / 5712 shown, `failed=0`, no audio queue overflows; one cumulative audio underrun/write error.
- 05:23:01 UTC: manager switches to the waiting service. Dock logging/SSH activity continues afterwards.

No kernel panic, OOM or Cedrus decode failure was found in this retained boot. These observations establish USB disappearance and normal waiting-screen recovery on the dock; they do not establish why the Switch stopped responding or prove the receiver caused it.

The retained prior logs end at 05:36 UTC; the current boot begins at 18:27 UTC and has no Frame Tap session before collection. The dock clock is also offset from the workstation. Therefore the 05:23 event cannot safely be identified as the user-reported last gaming session. The user subsequently placed the freeze approximately one hour before this investigation, so the retained morning disconnect is a different event. An unsaved interval may have been lost on reboot with Armbian RAM logging. On 2026-12-09 the user identified Switch undervolting as the cause of the freeze. The dock reliability fixes do not claim to fix or explain that undervolting failure.

## Validation

Host Release build and all nine CTest targets pass. English NV12 waiting-screen preview rendered and inspected at 1920×1080. Native arm64 build and all nine CTest targets also pass (analysis tools were supplied after an initial incomplete source copy). Candidate 2.1.1 was transactionally installed with a backup in `/root/sysdvr-211-before`; saved `SFT_DIRECT_NV12=1` is present in the idle process environment, manager and idle services are active, and no failed systemd units are reported. Kernel and boot configuration were unchanged. No live Switch stream was available during this installation. Native logs and deployment results are recorded in the local run directory.
