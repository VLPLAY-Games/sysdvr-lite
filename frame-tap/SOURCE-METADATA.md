# Optional source metadata for menu-only audio buffering

Status: console-validated for sysdvr-lite 2.1.0 (HOME, player selection and Persona game transitions).

Stock SFTR v2 contains no unambiguous active-source field. Packet size, frame
rate, picture size and idle status must not be used to enable a menu playback
budget on a game. The user's requirement is strict: preserve normal game audio.

The optional v0.7.23-dock-source1 module retains the 32-byte SFTR v2 layout,
VID/PID, commands, H.264 and PCM formats. It adds two flags on H.264 and PCM:

| Bit | Meaning |
| --- | --- |
| 0x0100 | Source classification is present |
| 0x0200 | This is a UI session (`g_ui_session_active`); valid with 0x0100 |

Explicit game: 0x0100 set, 0x0200 clear. Stock/unknown: neither flag present.
The dock requests this extension with SFTM alongside SFTK. Without SFTM the
module sends the original flags to stock viewers. SFTQ / viewer loss resets
negotiation. A stock v0.7.23 Linux viewer also decoded a tagged 60-frame test
recording with zero decode errors. Real USB compatibility remains to validate.

Only explicitly classified menu audio may use the larger software reservoir.
It is bounded to 192000 bytes (one second of PCM), not prefilled by one second.
ALSA remains at its existing 50ms parameter. All menu samples are retained
within that bound, including an individual legal 65536-byte PCM packet.

A source change clears old queued/ALSA audio before writing new-generation PCM.
The game and unknown-source software limits remain 19200 bytes (100ms); menu
packet size and pauses cannot enlarge that limit. A bounded byte FIFO avoids
an artificial packet-count limit for fragmented PCM. In-flight generation
cancellation prevents old writes from corrupting new-source accounting.

Stock modules remain accepted, but do not gain the menu-specific larger budget
without explicit classification. No heuristic enables that budget in games.
The previous low-latency recovery remains the fallback; menu sound quality with
stock metadata-free modules is still a documented limitation to resolve.

No clocks, FPS policy, video capture, memory donor, USB endpoint or encoding
settings change in this Switch patch. SysDVR sources, binary and service are
unchanged. The profile selector is a later separate change.

The original 2.0.0 series shipped 19 console patches; 2.1.0 carries the consolidated v0.7.26 integration. This document describes the metadata
subset, not the complete patch series. Only firmware22.5.0 was tested; menu/game
handoffs may pause. [Known issues](../docs/KNOWN-ISSUES.md).
