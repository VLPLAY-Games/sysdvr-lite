# Frame Tap receiver — sysdvr-lite 2.1.2

USB SFTR v2 receiver, Cedrus stateless H.264 decoder, DMA-BUF/Panfrost conversion and direct DRM/KMS output. The independent `dock/` build keeps the SysDVR runtime frozen at 1.3.1.

```sh
cmake -S dock -B build/dock -DCMAKE_BUILD_TYPE=Release
cmake --build build/dock --parallel 2
ctest --test-dir build/dock --output-on-failure
python3 dock/check-legacy.py
```

`frame-tap-video --continuous` is the permanent systemd worker. Optional numeric duration is a diagnostic mode. Video uses a two-slot compressed queue, decodes every access unit to preserve references and can skip obsolete presentation. It refuses CPU conversion fallback. Native1080p uses1088 storage rows and crops to visible1080.

Audio is48kHz stereoPCM. Explicit menu metadata permits a bounded larger reservoir for bursty system audio; game/unknown sources retain the low-latency policy. Source transitions cancel stale queued audio. These are separate paths from SysDVR.

`frame-tap-probe --seconds 60 --record capture.sftr` records a bounded diagnostic stream; the destination must not exist. `frame-tap-decode capture.sftr` validates the recorded H.264 offline. Framing is little-endian, bounded to4MiB and preserved across arbitrary reads. Malformed packets terminate a session rather than searching compressed/PCM data for magic. Rapid host restarts can need systemd retries to regain framing.

The current Switch source uses one integration patch on pinned upstream v0.7.26. It adds USB-only profiles, source metadata, system-menu audio, focus-aware transitions and dock backlight handling while retaining upstream audio and in-place capture fixes. See [Switch build](switch/README.md), [profiles](switch/USB-ONLY-PROFILES.md), [metadata](SOURCE-METADATA.md). Release 2.1.0 uses the tested v0.7.26 console binaries from the refreshed 2.0.0 package. Optional direct NV12 on H618 reduces dock processing; see [current validation](../docs/VALIDATION-2026-12-08.md) and [kernel installation](../docs/INSTALL-UPDATE-2.1.0.md).

For user installation, hardware validation and limitations see the [main README](../README.md). Diagnostic history is not a latency guarantee. The Witcher 3 loading/menu/gameplay audio and Persona 5 Royal including the third semester were checked without observed problems. The project build was tested only on firmware 22.5.0. Menu/game handoffs can pause briefly; Ultrahand may require a second initial opening. See [known issues](../docs/KNOWN-ISSUES.md).

## 2.1.1 maintenance release

The dock adds stricter decoder/DRM checks, independent audio recovery, NV12 framebuffer caching, on-demand GPU initialization, stage timing and transactional deployment. The reference-preserving two-slot queue remains; drop/IDR and transition-snapshot experiments are excluded. Short black game/menu transitions and rare audio underruns remain documented. Kernel and console binaries are unchanged. [Release validation](../docs/VALIDATION-2.1.1.md).

## 2.1.2 installer update (unreleased)

Installer and updater accept `--install-kernel` to fetch the pinned exp3 archive
with mandatory SHA256 verification and existing platform/boot rollback checks.
`--kernel-bundle PATH` retains offline installation. Reboot and confirmation
remain manual. The ordinary update preserves kernel and renderer settings.
Video/audio runtime and the stable Switch payload are unchanged from 2.1.1;
the unsuccessful Ultrahand experiment is excluded.
