# Frame Tap Switch build — v0.7.26 + one integration patch

Base: upstream v0.7.26, commit `68767a9d84b3bba373643bca807a6cdac2defa20` (normal release, not prerelease).
Apply this directory’s patch to a clean checkout of that exact tag. Do not apply the old v0.7.23 patch series as well.

This candidate retains upstream in-place video capture, audio fixes/mixing/volume and backlight retry handling. After the first hardware check, the source restores the original USB backlight latch without a four-second expiry; that revision and updated manager help were installed and verified by reading back the SD files; its backlight behavior still needs a hardware retest. Downstream changes provide USB-only transport and settings, game profiles 720p30/720p60/1080p30, separate HOME/system capture pacing at native 720p60, source metadata, system applet audio including MyPage and focus-based transitions.

Retail focus observation is gated by SFTM, as requested in upstream PR125. A reconnect fix weakly tracks the existing application proxy and opens/queries its current focus getter only for an SFTM receiver, initially and at 4 Hz, covering games whose getter was forwarded before connection or which are already paused in HOME. No additional AM getter/query is used without SFTM; disconnect releases the getter. The backlight latch also requires the SFTM receiver, so SFTQ from the dock (including HDMI removal) restores the panel. These reconnect changes are built for hardware retest, not yet confirmed. Stock viewers do not request SFTM.

The custom manager/overlay are carried forward from our tested downstream UI, rather than incorporating unrelated stock network/viewer settings. No automatic overclocking is introduced. Legacy network/webcam settings are ignored. Network source files are removed; the report protocol’s unused network enum returns failure.

Release 2.1.0 carries the tested v0.7.26 console binaries from the 2026-12-04 refresh of 2.0.0. The one integration patch and matching patched-source archive describe that build. Historical series remain in Git history. Dock kernel/renderer changes do not require another Switch binary update.

Latest owner checks passed late USB attach in HOME, HDMI removal/restoration with panel wake, return to game audio, system applet audio and Persona 1080p30. These supersede earlier pending-candidate notes below for those specific scenarios. A complete 720p60 game matrix and arbitrary firmware coverage are not claimed.

Broader regression checklist: HOME60; each game profile; Witcher loading/cutscenes/gameplay audio; Persona 1080p30; HOME/game and airplane-mode dialog; Album/Controller/MyPage audio; screen-off; USB/HDMI reconnect; dock-only latency/CMA and sustained stability. Verify the new in-place path is actually selected in console logs. No console CPU/latency benefit is claimed from upstream measurements alone.

Owner checked Controllers, Album and MyPage audio successfully on this candidate. Console logs confirm in-place video capture is active for Witcher gameplay; some UI surfaces fall back to the copy path after a pin failure. The owner also checked Persona 1080p30 and its audio; 720p60 was checked in HOME only. A five-minute Persona 1080p30 dock run had no client restarts, audio underruns, write errors or queue overflows. Dock packet-to-vblank timing averaged 20.33 ms (p95 24.37 ms; 7847 valid trace samples over approximately 262 seconds of the five-minute stability window). Client CPU averaged 7.48% of one core; free CMA stayed at 65.36 MiB of 128 MiB and CPU temperature was 57.7–59.9 C. This is not end-to-end latency or a controlled comparison with older builds.

## Apply and build

The only current patch is `0001-usb-dock-integration.patch`. It replaces the
entire old 21-patch v0.7.23 series; do not combine the two. Old source states
remain available from Git history and the v2.0.0 tag.

```sh
git clone --branch v0.7.26 https://github.com/TomasUribe/switch-frame-tap.git
cd switch-frame-tap
test "$(git rev-parse HEAD)" = 68767a9d84b3bba373643bca807a6cdac2defa20
git apply --check /path/to/sysdvr-lite/frame-tap/switch/0001-usb-dock-integration.patch
git apply /path/to/sysdvr-lite/frame-tap/switch/0001-usb-dock-integration.patch
```

Use devkitA64, a compatible libnx and portlibs (SDL2, SDL2_ttf, SDL2_image).
The overlay also needs libtesla. Build `manager` and `overlay` with `make`.
The module uses upstream `tier4/applet-mitm/build.sh` with `AMS_TREE` pointing
to a compatible Atmosphere source SDK; this candidate was built with 1.12.2.
Its libstratosphere forwarding patch is applied by that script. An SDK tree
is a build dependency, not firmware to install on the console.

Retain the matching upstream C21 launcher/donor (unchanged between 0.7.23 and
0.7.26). Install the built C20 module, manager NRO and overlay OVL in the paths
shown by the main README. Back up SD files first, preserve config.ini, and
reboot Atmosphere. See [profiles and limits](USB-ONLY-PROFILES.md).

CI checks the exact upstream commit, one-patch application, four downstream
fixtures and eight upstream policy/audio fixtures. These do not replace the
pending physical reconnect/profile checks. The matching release archive retains the tested console payload.

Late-game-attach audio candidate: keep retail audout interception available while Stream and Game audio are enabled even before a receiver connects, so existing PCM output sessions remain usable after late attach. PCM/debug reads remain gated by active capture. This adds forwarding IPC hops without a viewer; the owner confirmed restored audio in the late-attach scenario. Switch-side IPC overhead remains unmeasured; dock timings do not measure it. No additional buffering or AM patch is introduced.
