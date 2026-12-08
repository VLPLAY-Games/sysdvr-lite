# 2.1.0 installation and updating

Version 2.1.0 retains the tested GPU default and adds explicit opt-in kernel/NV12 installation.
The existing `/opt/sysdvr-dock-2.0.0` directory is retained as a compatible service
path. Its name does not select the renderer or kernel.

## Video selection

```sh
sudo ./install.sh --direct-nv12
sudo ./update.sh --direct-nv12
```

Explicitly request NV12 on a supported kernel. Stock/unsupported capabilities
retain GPU rendering. These flags **do not install or enable a custom kernel**.
The exp3 install/boot/confirm and userspace rollback checks are recorded below.

```sh
sudo ./update.sh --gpu
sudo ./update.sh
```

`--gpu` chooses GPU conversion. Omitting both flags preserves the saved preference
in `/etc/default/sysdvr-dock`. A new installation defaults to GPU. Other options
in that file and the existing `/etc/default/sysdvr-lite` are preserved. The old
research drop-in referring exactly to the experimental client path is migrated
by deployment, retaining its NV12 preference when no saved preference exists.
Other administrator-created drop-ins are not removed.

## Deployment and recovery

Clients are staged before workers stop, even if the input build directory is the
installed binary directory. The previous clients, manager, units, version and
video configuration are backed up. Failure during deployment or coordinator
restart restores these files and the previous active coordinator/legacy service.
Failed recovery evidence is retained in the reported `/opt/sysdvr-dock-backup.*`
directory. Successful deployment removes its temporary backup.

This is a rollback for **dock client deployment**, not the entire updater: apt,
git pull and the legacy client's earlier build/install are outside that
transaction. It is not a kernel rollback or proof that every subsequent USB
stream will start. Worker recovery remains the coordinator's responsibility.

Prebuilt downloads stage Frame Tap clients separately until this deployment,
rather than replacing the running client before its backup. Client archives
accept only the four expected regular files; traversal, symlinks and unexpected
entries are rejected before extraction. Runtime package names are validated.

## Audio recovery without extra latency

The existing 50 ms ALSA buffer and audio/video timing are retained. After an ALSA
write recovery, the first 240 stereo sample frames are faded in over their own
5 ms of existing playback time. No samples are inserted and no waiting queue is
added. Partial writes and EAGAIN preserve the fade progress and exact accepted
sample count. ALSA errors remain counted and are logged immediately with a
monotonic timestamp; the change does not hide errors.

A 136 ms input interruption still cannot be filled with real audio by a 50 ms
buffer. The owner explicitly declined increased buffering/latency. That source/
transport interruption and uneven video cadence remain unresolved.

## Validation scope

- Seven host CTest targets pass, with LeakSanitizer disabled for the ptrace sandbox.
- Seven native ARM64 targets pass, including injected EPIPE/EAGAIN/partial-write
  recovery and deployment failure rollback in an isolated filesystem.
- Full source `update.sh --no-pull --build` passed on the existing Orange Pi
  installation and retained NV12. Full `install.sh --yes --no-cma` also passed
  over that existing installation, preserving options and NV12. A complete fresh-OS/binary installation and
  kernel activation are separate release gates.
- Native packaging also passed: `pack-release.sh`, checksum validation, safe local
  binary extraction and deployment from `/opt/sysdvr-dock-download`; NV12 stayed
  enabled. The binary test used an artifact built locally on the board, not a
  published GitHub release download.
- The final audio recovery test additionally verifies a fade spanning five short
  packets, so the gain ramp is not restarted or abandoned at packet boundaries.

The updated clients remain installed on the dock. No extra playback buffering,
clock changes, kernel replacement, release publication or forced hardware reset
was performed by these updater/install tests. Detailed logs are retained locally
under `project-notes/release-2.1.0/`.

## Explicit kernel installation (2026-12-08 candidate)

The experimental branch now has an opt-in installer for the pinned exp3 bundle:

```sh
sudo ./update.sh --no-pull --build --kernel-bundle /absolute/path/kernel-exp3-staging.tar.gz --direct-nv12
# Or, after normal client installation:
sudo python3 dock/kernel/de33-nv12/install-kernel.py install /absolute/path/kernel-exp3-staging.tar.gz
sudo reboot
# After checking SSH, picture and HDMI audio, within five minutes of boot:
sudo python3 /var/lib/sysdvr-kernel/install-kernel.py confirm
# To restore the saved boot selection instead:
sudo python3 /var/lib/sysdvr-kernel/install-kernel.py rollback --reboot
```

`install.sh` accepts the same `--kernel-bundle PATH` option. Ordinary updates
still do not change the kernel. The archive must be supplied explicitly; this
candidate does not download an unpublished release asset. The mode preference
and kernel selection are separate: use `--direct-nv12` to request the renderer.

Installation accepts only ARM64 Armbian Orange Pi Zero 2W with the preserved
6.18.57-current-sunxi64 stock files and usrmerge layout. It verifies the complete
pinned archive before writing, refuses conflicting installed modules/Image,
stages only its versioned modules under `/usr/lib/modules`, runs depmod and
builds a matching initramfs/uInitrd. It preserves the installed DTB and firmware;
this is intentionally not an installer for arbitrary Armbian releases.

The actual previous boot links and environment are saved under
`/var/lib/sysdvr-kernel`; unrelated boot arguments stay intact. It does not reboot
by itself. An unconfirmed trial enables a five-minute **next-boot userspace**
rollback timer. Confirmation requires a new boot into the expected kernel.
The timer restores the saved selection and reboots if it runs. It cannot rescue
a kernel that never reaches systemd; physical microSD recovery is still needed.
Versioned files remain after rollback for investigation. Do not use another
kernel/package updater during a pending trial.

Host tests cover restoring links/environment, refusing rollback with a missing
saved boot target before changing the environment, preserving the prior
initramfs on reinstall, and refusing conflicting versioned boot files. New
initramfs/uInitrd pairs have content-versioned names, so a saved link continues
to refer to the previous bytes.

On the existing test board, installation and initramfs generation completed,
confirmation before reboot was refused, the generated kernel booted and
streamed 1080p30, and confirmation succeeded. A real systemd timer test used a
15-second runtime-only override: it restored exactly the recorded links and
removed the pending marker, then rebooted (boot ID changed). This tests the
userspace rollback path, not a pre-userspace failure or a stock-to-custom
migration on a clean OS. The timer's normal next-boot timeout remains 300 seconds.
The reboot request now uses `systemctl --no-block reboot` so the requesting
process can finish instead of waiting through its own shutdown.

The final full `update.sh --no-pull --build --kernel-bundle ... --direct-nv12`
path also passed on that existing board, including nine native CTest targets.
It booted the content-versioned uInitrd, resumed real 1920x1080 video and the NV12
plane, retained `/lib -> usr/lib`, and was explicitly confirmed. This does not
replace the remaining fresh-OS and stock-to-custom migration checks.
