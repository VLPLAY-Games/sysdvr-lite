# 2.1.2 development validation — 2026-12-10

Status: installed on the owner's Orange Pi Zero 2W, not published as a release.
Switch was disconnected for final deployment; final HDMI video/audio streaming
was not retested. Runtime source remains unchanged from 2.1.1 except the displayed
version. The previous stable Switch C20 was restored via MTP and read back with
SHA256 `6523d2601f27f9c105f5a33fcaa3b90fb7fbaca2147461b430c7bcd2f7ad54ab`.

## Included

- `--install-kernel` in installer/updater downloads the pinned 2.1.0 exp3 bundle.
  Whole-archive SHA256 is mandatory; the existing kernel installer also checks
  the member manifest and known Image hash before boot changes.
- Platform/pending-trial checks precede building/deploying the clients. Offline
  `--kernel-bundle PATH` remains supported; combining both flags is rejected.
- Kernel installation remains explicit, with manual reboot and post-boot
  confirmation. Ordinary updates preserve the kernel and renderer preference.
- Version metadata, waiting-screen build version and diagnostics identify 2.1.2.

## Checks

- Host and native ARM64 dock build: all 16 CTest suites pass.
- Kernel-download suite contains eight cases covering valid/corrupt/oversized
  downloads, network errors, conflicting flags, preflight-only operation,
  pending trials and failed downloads never invoking the boot installer.
- Deployment tests exercise fresh install, update, retained NV12 preference,
  failed first install, failed restart and unhealthy-worker rollback in a private
  filesystem with mocked systemd. No fresh physical OS install is claimed.
- Bash syntax, ShellCheck and frozen SysDVR 1.3.1 guard pass.
- Native `update.sh --no-pull --build` completed the actual source build, tests
  and transactional installation. Future source timestamps caused repeated
  Ninja reconfiguration because the board clock lagged the client; source
  timestamps were corrected without changing the boot configuration.
- Native release packer produced the three stripped binaries plus runtime
  package list. `fetch-binary.sh --stage-only` checked its sidecar SHA256 and
  staged the complete archive. The current deployer installed those exact files;
  each installed binary was compared byte-for-byte against the archive.
- Real HTTPS download on the board passed pinned SHA256 and full kernel-bundle
  verification (60 regular files). The downloaded kernel was **not installed**;
  existing exp3 remained active. Kernel reboot/rollback was not repeated on real
  hardware in this run; existing isolated rollback tests pass.
- `/boot/armbianEnv.txt` and `/boot/boot.cmd` hashes stayed unchanged. Both saved
  option files match the pre-update backup. Temporary USB diagnostic preload was
  removed. Manager and waiting worker were active, waiting worker had zero
  restarts at final inspection.

## Installed archive contents

| Binary | Bytes | SHA256 |
|---|---:|---|
| sysdvr-lite | 134592 | b8c9a8acca79d02d1a0cae7c9c40d7c6580f299e58200dd750831508ac99879f |
| frame-tap-video | 1183056 | 0ee4828ca8cbe19368b43f1a39f7da2ad623d127bc832d5b03fe169d807361f3 |
| dock-waiting | 1117256 | 3f838162aad4b12e509ed99a3a110bdb7b1834ed24b3135858360f838f86d0d3 |

## Excluded experiment and remaining issues

The overlay buffer-lease/snapshot candidate failed the owner's artifact test and
was rolled back. It is excluded from the maintained Switch patch and this dock
build. Screenshot click, airplane-dialog sound and Ultrahand artifacts/FPS loss
remain open. A subsequent 40-second raw USB capture contained 2001 video packets
and decoded in software without errors, but artifacts did not reproduce in that
capture; it does not establish the artifact source. No artifact fix or latency
improvement is claimed in 2.1.2.

Evidence and install logs are saved locally under
`project-notes/release-2.1.2/`; board source/logs are in `/opt/sysdvr-2.1.2`.
The board's pre-update backup is `/root/sysdvr-before-2.1.2.tar.gz`.
