#!/usr/bin/env bash
# Updates both sysdvr-lite 2.1.2 backends and their coordinator:
# pulls the latest code, installs any build package that is missing (for example if you removed it),
# rebuilds, installs the new binary and restarts the service.
# It does not touch the CMA setting or your service options (decoder, audio device), which live in
# /etc/default/sysdvr-lite. A board installed before that file existed gets it filled from its old unit.
#
# A board installed with install.sh --binary gets the prebuilt binary of the latest release instead of a build.
#
# Usage: sudo ./update.sh [--no-pull] [--build]
#        sudo ./update.sh --language en|ru  (change interface language only, no download or rebuild)
#   --direct-nv12  request supported direct NV12; --gpu selects GPU conversion
#   Omit both flags to preserve the saved video preference. Neither installs a kernel.
#   --install-kernel            download and install the validated exp3 kernel (manual reboot/confirmation)
#   --kernel-bundle PATH  explicitly install validated exp3 kernel; requires reboot/confirmation
#   --no-pull  rebuild the current checkout only          --build  build from source even if installed with --binary
set -euo pipefail

INTERFACE_LANGUAGE=""
DOCK_VIDEO_MODE=preserve
KERNEL_BUNDLE=""
INSTALL_KERNEL=0
UPDATE_OPTIONS=0
PULL=1
FORCE_BUILD=0
UNIT=sysdvr-lite.service

while [ $# -gt 0 ]; do
    case "$1" in
        --install-kernel) INSTALL_KERNEL=1; UPDATE_OPTIONS=1; shift ;;
        --kernel-bundle) KERNEL_BUNDLE="${2:?missing kernel archive}"; UPDATE_OPTIONS=1; shift 2 ;;
        --direct-nv12) DOCK_VIDEO_MODE=nv12; UPDATE_OPTIONS=1; shift ;;
        --gpu) DOCK_VIDEO_MODE=gpu; UPDATE_OPTIONS=1; shift ;;
        --language) INTERFACE_LANGUAGE="${2:?missing value}"; shift 2 ;;
        --no-pull) UPDATE_OPTIONS=1; PULL=0; shift ;;
        --build)   UPDATE_OPTIONS=1; FORCE_BUILD=1; shift ;;
        -h|--help) awk 'NR==1 {next} /^$/ {exit} /^#/ {sub(/^# ?/,""); print; next} {exit}' "$0"; exit 0 ;;
        *) echo "unknown option: $1" >&2; exit 2 ;;
    esac
done

die()  { echo "error: $*" >&2; exit 1; }
step() { echo; echo "==> $*"; }

# packages that are not installed (dpkg status "installed") out of the given names
missing_packages() {
    local p
    for p in "$@"; do
        [ "$(dpkg-query -W -f='${db:Status-Status}' "$p" 2>/dev/null || true)" = installed ] || echo "$p"
    done
}

# installs what is missing from the given names, does nothing when everything is there
ensure_packages() {
    local missing
    mapfile -t missing < <(missing_packages "$@")
    [ "${#missing[@]}" -gt 0 ] || { echo "all packages are installed"; return; }
    echo "missing packages: ${missing[*]}"
    export DEBIAN_FRONTEND=noninteractive
    apt-get update || die "apt-get update failed: check the internet connection and the system clock"
    apt-get install -y --no-install-recommends "${missing[@]}" || die "could not install: ${missing[*]}"
}

[ "$INSTALL_KERNEL" -eq 0 ] || [ -z "$KERNEL_BUNDLE" ] || die "choose --install-kernel or --kernel-bundle, not both"
[ "$(id -u)" -eq 0 ] || die "run as root: sudo ./update.sh"
[ "$(findmnt -no FSTYPE / 2>/dev/null)" != overlay ] || die "the read-only root is on (tools/readonly-root.sh): nothing written now would survive a reboot. Run: sudo tools/readonly-root.sh disable, reboot, run this again, then enable it and reboot"
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
[ -f "/etc/systemd/system/$UNIT" ] || die "the service is not installed, run ./install.sh first"
if [ -n "$INTERFACE_LANGUAGE" ]; then
    [ "$INTERFACE_LANGUAGE" = en ] || [ "$INTERFACE_LANGUAGE" = ru ] || die "--language must be en or ru"
    [ "$UPDATE_OPTIONS" -eq 0 ] || die "--language changes settings only; run the update separately"
    # shellcheck source=tools/language.sh
    . "$HERE/tools/language.sh"
    sysdvr_set_language /etc/default/sysdvr-lite "$INTERFACE_LANGUAGE"
    ACTIVE_UNIT="$UNIT"
    if systemctl is-enabled --quiet sysdvr-dock.service; then ACTIVE_UNIT=sysdvr-dock.service; fi
    systemctl restart "$ACTIVE_UNIT"
    sleep 2
    systemctl is-active --quiet "$ACTIVE_UNIT" || die "the service did not start; see journalctl -u sysdvr-lite"
    echo "Interface language: $INTERFACE_LANGUAGE. Service restarted; no download or rebuild."
    exit 0
fi
[ -f "$HERE/packages.txt" ] || die "$HERE/packages.txt not found: this is not a complete sysdvr-lite checkout"

if [ "$PULL" -eq 1 ]; then
    step "Fetching the latest version"
    [ -d "$HERE/.git" ] || die "$HERE is not a git checkout (use --no-pull to just rebuild)"
    ensure_packages git ca-certificates
    OLD="$(git -C "$HERE" rev-parse --short HEAD)"
    # run git as the owner of the checkout, so files do not become root-owned
    OWNER="$(stat -c %U "$HERE")"
    if [ "$OWNER" != root ] && [ "$(id -u)" -eq 0 ]; then
        sudo -u "$OWNER" git -C "$HERE" pull --ff-only
    else
        git -C "$HERE" pull --ff-only
    fi
    NEW="$(git -C "$HERE" rev-parse --short HEAD)"
    if [ "$OLD" = "$NEW" ]; then echo "already up to date ($NEW)"; else echo "updated $OLD -> $NEW"; fi
fi

# Reject unsupported kernel installation before building or deploying clients.
if [ "$INSTALL_KERNEL" -eq 1 ] || [ -n "$KERNEL_BUNDLE" ]; then
    ensure_packages python3 ca-certificates
    python3 "$HERE/tools/install-release-kernel.py" --check
fi

BINARY=0
[ -f "$HERE/.binary-install" ] && [ "$FORCE_BUILD" -eq 0 ] && BINARY=1

# read after the pull: the new version may need more packages
if [ "$BINARY" -eq 1 ]; then
    step "Installing the prebuilt binary"
    "$HERE/tools/fetch-binary.sh" --stage-only
else
step "Checking the build packages"
[ -f "$HERE/packages.txt" ] || die "$HERE/packages.txt not found after the pull"
mapfile -t PACKAGES < <(grep -vE '^[[:space:]]*(#|$)' "$HERE/packages.txt")
[ "${#PACKAGES[@]}" -gt 0 ] || die "$HERE/packages.txt lists no packages"
ensure_packages "${PACKAGES[@]}"

step "Building"
cmake -S "$HERE" -B "$HERE/build" -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build "$HERE/build"
fi
if [ "$BINARY" -eq 1 ]; then
    DOCK_BUILD=/opt/sysdvr-dock-download
else
    step "Building the USB dock clients"
    DOCK_BUILD="$HERE/build/dock"
    cmake -S "$HERE/dock" -B "$DOCK_BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Release
    cmake --build "$DOCK_BUILD" --parallel 2
    ctest --test-dir "$DOCK_BUILD" --output-on-failure
fi
# No live installation files are changed until both clients build and test.
if [ "$BINARY" -eq 0 ]; then install -m 755 "$HERE/build/sysdvr-lite" "$DOCK_BUILD/sysdvr-lite"; fi
OPTS_FILE="$DOCK_BUILD/sysdvr-lite.defaults"
UNIT_DST="/etc/systemd/system/$UNIT"
if [ -f /etc/default/sysdvr-lite ]; then
    cp /etc/default/sysdvr-lite "$OPTS_FILE"
else
    OPTS="$(sed -n 's#^ExecStart=[^ ]*sysdvr-lite[[:space:]]*##p' "$UNIT_DST" | head -1)"
    [ -n "$OPTS" ] || OPTS="--decoder v4l2 --drm --audio-device plughw:CARD=HDMI,DEV=0"
    printf 'SYSDVR_OPTS="%s"\n' "$OPTS" > "$OPTS_FILE"
fi
step "Installing automatic USB source selection"
sh "$HERE/dock/deploy.sh" "$DOCK_BUILD" "$DOCK_VIDEO_MODE"
if [ "$INSTALL_KERNEL" -eq 1 ] || [ -n "$KERNEL_BUNDLE" ]; then
    python3 "$HERE/tools/install-release-kernel.py" ${KERNEL_BUNDLE:+"$KERNEL_BUNDLE"}
fi
