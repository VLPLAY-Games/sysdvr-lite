# 2.1.0 installer/updater preparation

These changes are on the experimental branch; no 2.1.0 release tag is implied.
The existing `/opt/sysdvr-dock-2.0.0` directory is retained as a compatible service
path. Its name does not select the renderer or kernel.

## Video selection

```sh
sudo ./install.sh --direct-nv12
sudo ./update.sh --direct-nv12
```

Explicitly request NV12 on a supported kernel. Stock/unsupported capabilities
retain GPU rendering. These flags **do not install or enable a custom kernel**.
The exp3 kernel still needs separate installation/rollback acceptance.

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
