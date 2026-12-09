#!/usr/bin/env bash
# Installs the prebuilt sysdvr-lite binary from the latest GitHub release instead of building it on the board:
# no compiler and no development packages, only the run-time libraries. For Debian 13 (Armbian trixie) arm64.
#
# The release also carries a .sha256 file with the checksum of the archive; when it is there the archive is checked
# against it (this catches a damaged or cut download; it does not prove who published the release, that is what
# the HTTPS connection to GitHub is for). Releases made before 1.2.1 have no checksum: a warning is printed then.
#
# Usage: sudo tools/fetch-binary.sh [--stage-only] [URL or file]     (default: the latest release)
set -euo pipefail

ASSET=sysdvr-lite-linux-arm64-debian13.tar.gz
STAGE_ONLY=0
if [ "${1:-}" = --stage-only ]; then STAGE_ONLY=1; shift; fi
SRC="${1:-https://github.com/VLPLAY-Games/sysdvr-lite/releases/latest/download/$ASSET}"

die() { echo "error: $*" >&2; exit 1; }

[ "$(id -u)" -eq 0 ] || die "run as root: sudo $0"
# shellcheck disable=SC1091
. /etc/os-release
[ "${VERSION_ID:-}" = 13 ] && { [ "${ID:-}" = debian ] || [ "${ID_LIKE:-}" = debian ]; } || die "the prebuilt binary is made for Debian 13 (trixie), build from source instead (see the README)"
[ "$(uname -m)" = aarch64 ] || die "expected an arm64 system"

tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
export DEBIAN_FRONTEND=noninteractive
if [ -f "$SRC" ]; then
    cp "$SRC" "$tmp/archive.tar.gz"
    [ ! -f "$SRC.sha256" ] || cp "$SRC.sha256" "$tmp/archive.sha256"
else
    command -v curl >/dev/null || { apt-get update && apt-get install -y --no-install-recommends curl ca-certificates; }
    echo "downloading $SRC"
    curl -fsSL --retry 3 -o "$tmp/archive.tar.gz" "$SRC" || die "download failed (is there a release with a prebuilt binary yet?)"
    curl -fsSL --retry 3 -o "$tmp/archive.sha256" "$SRC.sha256" 2>/dev/null || rm -f "$tmp/archive.sha256"
fi
if [ -f "$tmp/archive.sha256" ]; then
    expected="$(awk 'NR == 1 {print $1}' "$tmp/archive.sha256")"
    actual="$(sha256sum "$tmp/archive.tar.gz" | awk '{print $1}')"
    [ -n "$expected" ] && [ "$expected" = "$actual" ] || die "the checksum of the archive does not match (expected ${expected:-none}, got $actual): the download is damaged, try again"
    echo "checksum ok ($actual)"
else
    echo "warning: this release has no checksum file, the archive is not verified" >&2
fi
# Accept only the four flat regular files emitted by pack-release.sh.
command -v python3 >/dev/null || { apt-get update && apt-get install -y --no-install-recommends python3; }
python3 - "$tmp/archive.tar.gz" "$tmp" <<'PYSAFE'
import pathlib,sys,tarfile
root=pathlib.Path(sys.argv[2]);expected={'sysdvr-lite','frame-tap-video','dock-waiting','runtime-packages.txt'}
files={};total=0
with tarfile.open(sys.argv[1], 'r:gz') as archive:
    for entry in archive:
        name=entry.name.removeprefix('./')
        if name not in expected or name in files or not entry.isfile():
            raise SystemExit('Unexpected or unsafe client archive member: '+entry.name)
        total+=entry.size
        if total>200*1024*1024:raise SystemExit('Client archive too large')
        files[name]=archive.extractfile(entry).read()
if files.keys()!=expected:raise SystemExit('Incomplete client archive')
for name,data in files.items():(root/name).write_bytes(data)
PYSAFE
[ -f "$tmp/sysdvr-lite" ] && [ -f "$tmp/frame-tap-video" ] && [ -f "$tmp/dock-waiting" ] && [ -f "$tmp/runtime-packages.txt" ] || die "expected a complete dock archive (SysDVR and both dock clients); use source installation if no complete binary is available"

mapfile -t PACKAGES < <(grep -vE '^[[:space:]]*(#|$)' "$tmp/runtime-packages.txt")
[ "${#PACKAGES[@]}" -gt 0 ] || die "the archive lists no packages"
for package in "${PACKAGES[@]}"; do
    [[ "$package" =~ ^[a-z0-9][a-z0-9+.-]*(:arm64)?$ ]] || die "invalid runtime package name: $package"
done
MISSING=()
for package in "${PACKAGES[@]}"; do
    if [ "$(dpkg-query -W -f='${db:Status-Status}' "$package" 2>/dev/null || true)" != installed ]; then
        MISSING+=("$package")
    fi
done
if [ "${#MISSING[@]}" -gt 0 ]; then
    apt-get update
    apt-get install -y --no-install-recommends "${MISSING[@]}"
fi

# Rename complete files atomically, including when a worker is still running.
install -d /opt/sysdvr-dock-download
for bin in sysdvr-lite frame-tap-video dock-waiting; do
    install -m 755 "$tmp/$bin" "/opt/sysdvr-dock-download/$bin.new"
    mv -f "/opt/sysdvr-dock-download/$bin.new" "/opt/sysdvr-dock-download/$bin"
done
# Caller-generated options must never survive into a later download.
rm -f /opt/sysdvr-dock-download/sysdvr-lite.defaults
/opt/sysdvr-dock-download/sysdvr-lite --version | head -1 || die "the staged binary does not start"
if [ "$STAGE_ONLY" -eq 0 ]; then
    HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
    sh "$HERE/dock/deploy.sh" /opt/sysdvr-dock-download preserve
fi
