# Experimental H618 DE33 NV12 driver

Status, 2.1.0 / 2026-12-08: **exp3 passes native/scaled synthetic patterns and live
1080p30; direct NV12 remains experimental**. The owner now keeps the custom
kernel and direct client enabled on the test board. Stock kernel and production
client are preserved. Release 2.1.0 provides these patches and an explicit opt-in kernel-bundle installer; ordinary client updates do not change the kernel.
See [two-minute results and outstanding cadence issues](../../../docs/NV12-VALIDATION.md).

## Source baseline

The patch now targets Linux 6.18.57 with the complete 575-patch Armbian
`sunxi-6.18/series.conf` at installed build commit
`fac57a02f1c6ff2221a3f3099a1094dcdf41be26`. The source kernel revision is
`2ff600d29ee478d0a8d46ef8a58afb5e038fe692` (Linux 6.18.57).
The four original source hashes are recorded in `source-hashes.json`.
The original shortened reconstruction omitted fixes outside `patches.drm`.
The full series already corrects coefficient step indexing; the updated
candidate preserves that implementation instead of reapplying those changes.

Run `python3 check-base.py /path/to/prepared-linux` before applying the patch.
It checks exact source hashes and runs a non-mutating, zero-fuzz patch dry-run.
Do not apply it blindly to upstream Linux, a different Armbian revision, or RPi.

## Candidate changes

- Default disabled. The experimental kernel uses the built-in parameter
  `sun50i_planes.experimental_nv12=1`; stock kernels remain unaffected.
- Copy the device's immutable quirks before enabling physical VI channel 0.
  Other physical channels and UI layers retain their original format lists.
- Advertise just NV12 in addition to the existing RGB formats on that channel.
  Existing per-channel CSC handles BT.709 limited range.
- Use DE33 scaler enable sequencing from archived Armbian 6.12 work: coefficient
  programming while enabled, without the older DE2/DE3 COEFF_RDY bit.
- Preserve the existing Armbian chroma/vertical coefficient step fixes.
- Reject fractional/odd crops, downscaling, offscreen placement, and dimensions
  above 1920x1080 before MMIO programming. Initial cases are native 1080p and
  720p -> 1080p, including 1080 visible lines inside a 1088-line allocation.
- Disable the experimental scaler when disabling its VI layer.
- Keep RGB scaling disabled in atomic validation, even on the experimental layer.

The existing physical-channel register map is retained:
`scaler = 0x4000 + physical_channel * 0x20000`. This is based on the archived
register layout, not a new measurement of the hardware. Register layout,
coefficient sequencing, clock/routing and CSC still need hardware validation.

## Checks completed

- All 575 enabled patches from the installed Armbian series applied to Linux 6.18.57.
- Updated three driver translation units cross-compiled for ARM64 using GCC 13.
  Complete Image and all 54 modules subsequently built successfully.
- Exact baseline check and candidate patch dry-run passed without fuzz.
- The three changed C translation units compiled as kernel objects with GCC 13
  and `W=1` against local x86_64 Linux 6.17.0-35 headers. This checks C/API use
  against nearby headers; it is **not** an ARM64 build, full module link, target
  6.18.57 compatibility check, or proof of correct hardware programming.
- Frozen SysDVR guard passed.

Object smoke-check used copies of the prepared sun4i headers and the three C
files in a temporary external Kbuild directory, with this Makefile:

```make
obj-m += sun50i_planes.o sun8i_vi_layer.o sun8i_vi_scaler.o
```

```sh
make -C /usr/src/linux-headers-6.17.0-35-generic \
  M=/tmp/sysdvr-nv12-compile CC=gcc-13 W=1 \
  sun50i_planes.o sun8i_vi_layer.o sun8i_vi_scaler.o
```

## Original pre-boot checklist (historical)

Items 1–5 below describe the original preparation sequence; exp3 build, boot,
patterns and live 1080p30 have since passed. Current remaining release gates are
listed in [2.1.0 readiness](../../../docs/RELEASE-2.1.0-READINESS.md).

1. Obtain the exact target kernel source/config and its complete Armbian patch
   series; reconcile the four source hashes and build ARM64 kernel/DTB/modules
   under a separate kernel release suffix. Never overwrite the active package.
2. Prepare a boot selection with the existing Image, DTB and initrd retained.
   Current `/boot/boot.cmd` loads only `/boot/Image` and `/boot/uInitrd`; no
   independently tested automatic fallback exists. A delayed userspace rollback
   cannot recover a kernel that never starts. Establish physical SD/UART recovery
   or a proven bootloader fallback before trying the new kernel.
3. First boot with the experimental flag disabled and verify normal RGB video,
   HDMI sound, networking and rollback. Then enable the flag on the test image.
4. Confirm NV12 appears only on physical VI0. Use atomic TEST_ONLY, then known
   NV12 color patterns in native 1080p before using live decoder allocations.
5. Verify BT.709 limited-range blacks/whites/colors, 1088 padding crop, gradients,
   fine chroma edges, native 720p and 720p -> 1080p. Watch kernel errors/CMA.
6. Test buffer replacement, waiting screen, game/HOME resolution changes,
   ordinary user HDMI reconnect and USB reconnect. Do not force DRM sysfs or
   unbind USB controllers. Verify GPU fallback after NV12 rejection.
7. Repeat the same-session latency comparison. The later exp3 results below
   establish reduced dock processing time; end-to-end latency is not measured.

## References and attribution

The scaler enable sequence is adapted from work by Jernej Skrabec and Ryan
Walklin, retained in Armbian's 6.12 archive. No claim of original register discovery
is made here.

- [Armbian pinned 6.18 DRM series](https://github.com/armbian/build/tree/27e2f527c6293947a64ed865045dbaa682080e27/patch/kernel/archive/sunxi-6.18/patches.drm)
- [Archived DE33 scaler patch](https://github.com/armbian/build/blob/27e2f527c6293947a64ed865045dbaa682080e27/patch/kernel/archive/sunxi-6.12/patches.drm/drm-sun4i-de33-vi_scaler-add-Display-Engine-3.3-DE33-support.patch)
- [Archived scaler enable sequencing](https://github.com/armbian/build/blob/27e2f527c6293947a64ed865045dbaa682080e27/patch/kernel/archive/sunxi-6.12/patches.drm/drm-sun4i-vi_scaler-refactor-vi_scaler-enablement.patch)
- [Archived YUV coefficient handling](https://github.com/armbian/build/blob/27e2f527c6293947a64ed865045dbaa682080e27/patch/kernel/archive/sunxi-6.12/patches.drm/drm-sun4i-support-YUV-formats-in-VI-scaler.patch)

## 2026-12-07 test preparation

The complete installed Armbian series already fixes chroma coefficient indexing;
that code is preserved. The revised NV12 driver has passed ARM64 object compilation. The exact Wi-Fi
driver source revision is included for the full module build. Full Image/modules compilation completed successfully.
The test config uses a distinct `-nv12-exp1` release, omits debug information,
and retains the currently used modules through localmodconfig. This is not a
replacement release kernel and requires all of its own rebuilt modules.

`pattern.c` uses contiguous CMA DMA-BUF storage with CPU synchronization and the
same NV12 atomic backend. Its default action is TEST_ONLY; `--show` displays a
15-second BT.709 color-bar/grayscale pattern, with white visible bottom rows and
poisoned coded-height padding. `--720` tests 720p scaling on the current CRTC.
It refuses to modeset or proceed without DRM master. Stop the normal workers
before a hardware test; restore them afterwards.

The rollback script and units are **templates, not installed by the client**.
They are pinned to this board's stock version. They can restore boot symlinks and
environment then reboot after userspace starts. They cannot recover a kernel
that never reaches systemd; physical microSD recovery was confirmed available.

## Hardware result, 2026-12-07

- Built Image SHA-256: `1608b942a2c215f3f5983105038e080c30e06bcad7b8778c7187711b05ab93e9`.
- Both boots into `6.18.57-nv12-exp1` succeeded: first with the opt-in flag off,
  then on. Wi-Fi/SSH, normal GPU-rendered 1080p30 game video, EDID, HDMI audio
  device and the dock manager remained available. SSH took time to return.
- With opt-in enabled, DRM plane 33 advertises NV12 and atomic TEST_ONLY accepts
  a 1920x1088 allocation cropped to 1920x1080.
- Blocking atomic presentation of the synthetic CMA-backed NV12 pattern also
  completed, then the plane was disabled and the ordinary GPU path resumed.
- **Visual correctness FAILED**: the user photo shows incorrect colors,
  particularly red/magenta/black and the gray ramp, plus a thin green bottom edge.
  This is not a successful NV12 implementation. Do not enable it by default.
- The test deliberately poisons coded-height padding; the bottom-edge result is
  consistent with chroma filtering reading that padding, but the exact driver
  cause is not yet isolated. Existing GPU shader clamping cannot fix this path.
- Color errors require investigation of DE33 CSC register layout, input offsets,
  coefficient precision and the scaler's chroma path. Do not fix them by arbitrary
  brightness/color adjustments or hide the boundary with a black strip.
- No live Switch NV12 stream, 720p scaling test, latency comparison or stability
  claim was made after the failed color pattern. Those remain pending.
- The stock kernel and boot settings were selected for restoration immediately
  after the visual failure. The experimental files remain separately versioned.

The developer's earlier discussion also notes incomplete DE33 YUV scaling:
https://lists.infradead.org/pipermail/linux-arm-kernel/2025-February/1003963.html
This is context, not a diagnosis of this photo.

Restoration was verified over SSH: `6.18.57-current-sunxi64`, original Image/uInitrd
links, production binary SHA `6123c3ecb1c742abd465816a712bd03ff72201f05de95565e3cedb6f008ea8fb`,
normal manager/waiting screen and 256-byte EDID. The timer is disabled and its
armed marker removed. The user had already unplugged Switch and declined another
reconnect test at this point. Experimental versioned files remain unselected.

### Follow-up isolation

A neutral-chroma gray ramp also failed visually in exp1; removing all extra coded
padding (`--tight`) did not correct it. Thus padding does not explain the overall
color failure. CSC/pitch/address/size readbacks match the expected setup. Ordinary
filter RAM readback does not match the uploaded table, but LUT reads may need a
special access mode, so this alone is not proof of failed coefficient writes.

A separately built exp2 changes only coefficient programming order (scaler stopped
while loading). Its bounded automatic test booted, displayed/cleared a synthetic
pattern and returned to stock successfully. Colors remain **visually unverified**.
The exp2 delta/results are kept in local research notes; the patch in this directory
still describes exp1, not a validated fix. Production worker and legacy SysDVR remain
unchanged. No live NV12 performance result is available.

### Exp3: coefficient SRAM access fix

Apply `0002-experimental-lut-access.patch` **after** `0001-experimental-nv12.patch`.
`lut-source-hashes.json` records that second patch's exact input/output hashes.
Adapted from gilankpam/sbc-groundstations at
`d2a5861647c395501395ff9601deeddc7b84a278`, patch
[0004-de33-vsu-coeff-lut-access](https://github.com/gilankpam/sbc-groundstations/blob/d2a5861647c395501395ff9601deeddc7b84a278/board/orangepi/zero2w/linux-patches/0004-drm-sun4i-de33-vsu-coeff-lut-access.patch).

The DE top LUT access bit opens CPU access to coefficient SRAM. This adaptation
allows the specific register through the clock regmap whitelist, supplies that
regmap only to opt-in VI0, serializes coefficient access and restores the previous
bit state afterwards. Exp2's stopped-scaler hypothesis is discarded.

User photos and confirmation show correct gray ramp and all eight color bars on
exp3 at native 1920x1080 from a 1088-line allocation with poisoned padding. The
former green edge is not visible in that test. No live decoder, 720 scaling,
resolution-transition, latency or long stability claim follows from this result.
Do not enable by default or add to installer yet.

### Live exp3 follow-up

User also confirmed correct 720p->1080p synthetic scaling and actual 1080p30 NV12 picture/sound. A single-session GPU/NV12/GPU comparison measured 13.477/6.182/13.494ms arrival-to-submission, about60s of full windows per mode. This establishes a7.304ms processing reduction, not an equal visible/end-to-end latency reduction: vblank timing drifted. No NV12 rejection/fallback or audio underrun/write/queue errors in the session. Long stability and transition/reconnect tests remain pending. Stock kernel restored; this is still not a production default.

### Current test-board deployment

The later two-minute acceptance passed and the owner requested retaining exp3.
Processing averaged6.143 ms, arrival-to-vblank12.549 ms. Audio counters were zero,
but23/3600 display intervals exceeded42 ms and post-restart cadence was less
even. This does not complete reconnect/transition/long-stability validation.

Never extract a module archive at filesystem root: on usrmerge systems it can
replace `/lib -> usr/lib` and break the dynamic loader. Stage files in a separate
directory and copy only the exact versioned module directory into
`/usr/lib/modules/`, preserving the stock version. Keep named kernel/initramfs
files and the original boot selection. The systemd rollback timer only works if
userspace boots; it is not a bootloader fallback. Physical SD recovery is needed
if the kernel cannot boot. No generic unattended kernel installer is provided.

### Verified staging bundle (release preparation)

`kernel-bundle.py pack PREPARED_SOURCE MODULE_ROOT OUTPUT.tar.gz` packages the
exact exp3 Image plus config, System.map and its versioned modules. The Image is
pinned to the SHA-256 of the tested build. `MODULE_ROOT` contains the
`6.18.57-nv12-exp3` directory. Build/source links back to the build machine are
excluded; all other symlinks are rejected. The archive deliberately has no `/lib`
or `/boot` directory entries and contains only regular files.

`kernel-bundle.py verify OUTPUT.tar.gz` checks member paths, duplicates, size,
board/version, Image identity and every manifest hash without extracting or
installing anything. The manifest detects damage; trust in the downloaded
publisher still comes from the release delivery channel, not a self-contained
hash list. The bundle lacks an initramfs, DTB and firmware and is **not a complete
installer**. Do not extract it at `/`. Activation/update/rollback still need their
own board acceptance before a production 2.1.0 release.

### Explicit installer candidate, 2026-12-08

`install-kernel.py` adds board-restricted staging, initramfs generation, boot
selection, explicit confirmation and saved-selection rollback. The client
installer/updater expose it through `--kernel-bundle PATH`; no default update
changes the kernel. See [commands and limits](../../../docs/INSTALL-UPDATE-2.1.0.md#explicit-kernel-installation-2026-12-08-candidate).
This supersedes the earlier statement that no installer exists, but does not
claim hardware installation or bootloader fallback acceptance.


## 2.1.0 corresponding kernel source

Release asset `sysdvr-lite-opi-nv12-kernel-source-2.1.0.tar.gz` carries the
prepared Linux 6.18.57 tree used for exp3, including the full applied Armbian
series, both NV12 patches, uwe5622 source and the actual `.config`. GPL notices
and upstream COPYING/LICENSES are retained. The binary bundle includes config
and System.map, and has a SHA-256 sidecar. The corresponding source is separate
from the much smaller dock repository source archive.

Build on an ARM64 toolchain host with GCC13, binutils2.42, make, bison, flex,
bc, libssl/libelf development packages and Python3. After unpacking:

```sh
make ARCH=arm64 clean
make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- olddefconfig
make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- -j2 Image modules
```

For native ARM64 builds omit CROSS_COMPILE. Original build metadata was
KBUILD_BUILD_USER=vlplay, KBUILD_BUILD_HOST=nv12-experiment,
KBUILD_BUILD_VERSION=3, timestamp `Mon Dec 7 20:31:44 MSK 2026`; compiler was
Ubuntu GCC13.3.0-6ubuntu2~24.04.1. Compiler/environment differences can change
Image identity; `kernel-bundle.py` deliberately accepts only the published,
hardware-tested Image SHA. Do not strip/remove source license notices or mix
modules from a separately rebuilt image carrying the same release suffix.
