#!/usr/bin/env bash
# Installer for sysdvr-lite 2.1.2 (SysDVR + Frame Tap USB dock).
#
# SUPPORTED ONLY: Orange Pi Zero 2W running Armbian (Debian based).
# It syncs the clock if needed, installs git and the build dependencies, clones the repository
# (when run through curl), raises the CMA pool to 128 MB, builds and installs the client and
# enables it as a systemd service that starts at boot and waits for the Switch.
#
# From a checkout:  sudo ./install.sh [options]
# Straight from the web, nothing downloaded beforehand:
#   curl -fsSL https://raw.githubusercontent.com/VLPLAY-Games/sysdvr-lite/main/install.sh | sudo bash -s -- [options]
#
# Options:
#   --audio-device ALSA_DEVICE   default plughw:CARD=HDMI,DEV=0
#   --decoder v4l2|ffmpeg        default v4l2 (hardware)
#   --dir PATH                   where the repository is cloned when run through curl (default /opt/sysdvr-lite)
#   --stock-sysdvr               the console has the stock SysDVR, not the patched sysmodule of this project: no
#                                message window when the game leaves the console screen, as in version 1.0
#   --no-cma                     do not touch the CMA setting
#   --video-mode WxH[@HZ]        make the kernel use this display mode from boot (default rate 60), for a TV that shows
#                                nothing before the stream, e.g. --video-mode 1280x720; "off" removes it again
#   --binary                     install the prebuilt binary of the latest release instead of building it (Debian 13)
#   --force                      try another arm64 board or distro (Debian based): skips the Orange Pi Zero 2W check
#   --language en|ru             interface language (asked on first interactive install, default en)
#   --direct-nv12                request direct NV12 (requires separately installed supported kernel; GPU fallback)
#   --install-kernel            download and install the validated exp3 kernel (manual reboot/confirmation)
#   --kernel-bundle PATH        explicitly install validated exp3 kernel; requires reboot/confirmation
#   --gpu                        use GPU conversion; omit both flags to preserve the preference
#   --yes, -y                    do not ask for confirmation (required when there is no terminal)

# The whole script is one function: bash must read it completely before running anything, otherwise
# commands that read stdin would swallow the rest of the script when it is piped from curl.
main() {
set -euo pipefail

AUDIO_DEVICE="plughw:CARD=HDMI,DEV=0"
DECODER="v4l2"
SET_CMA=1
VIDEO_MODE=""             # --video-mode: kernel video= parameter, or "off"
INTERFACE_LANGUAGE=""
DOCK_VIDEO_MODE=preserve
KERNEL_BUNDLE=""
INSTALL_KERNEL=0
ASSUME_YES=0
FORCE=0
BINARY=0                  # prebuilt binary instead of a build on the board
BINARY_SRC=""             # (testing) archive or URL to take it from instead of the latest release
NOTICE_OPT=""             # " --no-notice" for the options file
OPTS_GIVEN=0              # --audio-device or --decoder was passed: write the options file even if there is one
OPTS_FILE=/etc/default/sysdvr-lite
REPO_URL="${SYSDVR_REPO:-https://github.com/VLPLAY-Games/sysdvr-lite}"
INSTALL_DIR=/opt/sysdvr-lite
ENV_FILE="${SYSDVR_ENV_FILE:-/boot/armbianEnv.txt}"   # override only for testing
APT_OPTS=()

die()  { echo "error: $*" >&2; exit 1; }
step() { echo; echo "==> $*"; }
usage() {
    if [ -f "${BASH_SOURCE[0]:-}" ]; then awk 'NR==1 {next} /^$/ {exit} /^#/ {sub(/^# ?/,""); print; next} {exit}' "${BASH_SOURCE[0]}"
    else echo "see the header of install.sh or the README: $REPO_URL"; fi
}

while [ $# -gt 0 ]; do
    case "$1" in
        --install-kernel) INSTALL_KERNEL=1; shift ;;
        --kernel-bundle) KERNEL_BUNDLE="${2:?missing kernel archive}"; shift 2 ;;
        --direct-nv12) DOCK_VIDEO_MODE=nv12; shift ;;
        --gpu) DOCK_VIDEO_MODE=gpu; shift ;;
        --language) INTERFACE_LANGUAGE="${2:?missing value}"; shift 2 ;;
        --audio-device) AUDIO_DEVICE="${2:?missing value}"; OPTS_GIVEN=1; shift 2 ;;
        --decoder)      DECODER="${2:?missing value}"; OPTS_GIVEN=1; shift 2 ;;
        --stock-sysdvr) NOTICE_OPT=" --no-notice"; OPTS_GIVEN=1; shift ;;
        --dir)          INSTALL_DIR="${2:?missing value}"; shift 2 ;;
        --no-cma)       SET_CMA=0; shift ;;
        --video-mode)   VIDEO_MODE="${2:?missing value}"; shift 2 ;;
        --force)        FORCE=1; shift ;;
        --binary)       BINARY=1; shift ;;
        --binary-from)  BINARY=1; BINARY_SRC="${2:?missing value}"; shift 2 ;;
        --yes|-y)       ASSUME_YES=1; shift ;;
        -h|--help)      usage; exit 0 ;;
        *) echo "unknown option: $1" >&2; exit 2 ;;
    esac
done

[ "$INSTALL_KERNEL" -eq 0 ] || [ -z "$KERNEL_BUNDLE" ] || die "choose --install-kernel or --kernel-bundle, not both"
[ "$(id -u)" -eq 0 ] || die "run as root (sudo)"
[ "$(findmnt -no FSTYPE / 2>/dev/null)" != overlay ] || die "the read-only root is on (tools/readonly-root.sh): nothing written now would survive a reboot. Run: sudo /opt/sysdvr-lite/tools/readonly-root.sh disable, reboot, run this again, then enable it and reboot"
[ -z "$INTERFACE_LANGUAGE" ] || [ "$INTERFACE_LANGUAGE" = en ] || [ "$INTERFACE_LANGUAGE" = ru ] || die "--language must be en or ru"
[ "$DECODER" = v4l2 ] || [ "$DECODER" = ffmpeg ] || die "--decoder must be v4l2 or ffmpeg"
if [ -n "$VIDEO_MODE" ] && [ "$VIDEO_MODE" != off ]; then
    [[ "$VIDEO_MODE" =~ ^[0-9]{3,4}x[0-9]{3,4}(@[0-9]{2,3})?$ ]] || die "--video-mode must look like 1280x720 or 1920x1080@60, or be off"
    [[ "$VIDEO_MODE" == *@* ]] || VIDEO_MODE="$VIDEO_MODE@60"
fi

# ---- platform check -------------------------------------------------------------------------
step "Checking the platform"
MODEL="$(tr -d '\0' < /proc/device-tree/model 2>/dev/null || true)"
case "$MODEL" in
    *"Orange Pi Zero 2W"*|*"OrangePi Zero 2W"*|*"Orange Pi Zero2W"*) ;;
    *) if [ "$FORCE" -eq 1 ]; then
           echo "warning: '${MODEL:-unknown board}' is not the tested Orange Pi Zero 2W, going on because of --force"
       else
           die "this installer only supports the Orange Pi Zero 2W (detected: '${MODEL:-unknown}'); other arm64 boards: try --force"
       fi ;;
esac
if [ ! -f /etc/armbian-release ] && [ ! -f /boot/armbianEnv.txt ] && [ "$FORCE" -ne 1 ]; then die "this installer only supports Armbian (other Debian based systems: try --force)"; fi
. /etc/os-release
[ "${ID:-}" = debian ] || [ "${ID_LIKE:-}" = debian ] || die "this installer only supports Debian based systems (found ${PRETTY_NAME:-unknown})"
[ "$(uname -m)" = aarch64 ] || die "expected an arm64 system"
echo "Board: $MODEL / ${PRETTY_NAME:-} / kernel $(uname -r)"

if [ "$ASSUME_YES" -ne 1 ]; then
    echo "This will sync the clock, install packages, edit $ENV_FILE (CMA) and enable the sysdvr-dock service."
    # when piped from curl stdin is the script, so the answer is read from the terminal
    { : </dev/tty; } 2>/dev/null || die "no terminal to ask on, run again with --yes"
    read -r -p "Continue? [y/N] " ans </dev/tty || ans=""
    case "$ans" in y|Y|yes) ;; *) echo "aborted"; exit 1 ;; esac
fi

# ---- clock ----------------------------------------------------------------------------------
# The board has no battery clock: after a power loss the date is wrong and TLS certificates and
# apt repository metadata are rejected as "not yet valid".
clock_synced() { [ "$(timedatectl show -p NTPSynchronized --value 2>/dev/null || true)" = yes ]; }

step "Checking the system clock"
if clock_synced; then
    echo "synchronized: $(date)"
else
    echo "not synchronized ($(date)), enabling network time"
    if ! timedatectl set-ntp true 2>/dev/null; then
        # no time service installed: apt cannot be trusted with the wrong date, so skip its date check once
        DEBIAN_FRONTEND=noninteractive apt-get -o Acquire::Check-Date=false -o Acquire::Check-Valid-Until=false update || true
        DEBIAN_FRONTEND=noninteractive apt-get -o Acquire::Check-Date=false -y --no-install-recommends install systemd-timesyncd || true
        timedatectl set-ntp true 2>/dev/null || true
    fi
    for _ in $(seq 30); do clock_synced && break; sleep 2; done
    if clock_synced; then
        echo "synchronized: $(date)"
    else
        echo "warning: the clock is still not synchronized (no internet?), continuing with the date check of apt disabled" >&2
        APT_OPTS=(-o Acquire::Check-Date=false -o Acquire::Check-Valid-Until=false)
    fi
fi

# ---- source ---------------------------------------------------------------------------------
# Run from a checkout: build that checkout. Run through curl / process substitution: clone it.
HERE=""
SELF="${BASH_SOURCE[0]:-}"
if [ -n "$SELF" ] && [ -f "$SELF" ]; then
    SELF_DIR="$(cd "$(dirname "$SELF")" && pwd)"
    if [ -f "$SELF_DIR/CMakeLists.txt" ] && [ -f "$SELF_DIR/packages.txt" ]; then HERE="$SELF_DIR"; fi
fi

export DEBIAN_FRONTEND=noninteractive

if [ -z "$HERE" ]; then
    if ! command -v git >/dev/null; then
        step "Installing git"
        apt-get "${APT_OPTS[@]}" update
        apt-get "${APT_OPTS[@]}" install -y --no-install-recommends git ca-certificates
    fi
    step "Getting the source into $INSTALL_DIR"
    if [ -d "$INSTALL_DIR/.git" ]; then
        git -C "$INSTALL_DIR" pull --ff-only
    elif [ -e "$INSTALL_DIR" ] && [ -n "$(ls -A "$INSTALL_DIR" 2>/dev/null)" ]; then
        die "$INSTALL_DIR exists and is not a sysdvr-lite checkout, pick another place with --dir"
    else
        git clone --depth 1 "$REPO_URL" "$INSTALL_DIR"
    fi
    HERE="$INSTALL_DIR"
fi
echo "Source: $HERE ($(git -C "$HERE" rev-parse --short HEAD 2>/dev/null || echo 'not a git checkout'))"

# shellcheck source=tools/language.sh
. "$HERE/tools/language.sh"
if [ -z "$INTERFACE_LANGUAGE" ]; then
    INTERFACE_LANGUAGE="$(sysdvr_get_language "$OPTS_FILE")"
    if ! grep -q '^SYSDVR_LANGUAGE=' "$OPTS_FILE" 2>/dev/null && [ "$ASSUME_YES" -eq 0 ]; then
        echo 'Interface language / Язык интерфейса:'
        echo '  1) English'
        echo '  2) Русский'
        while true; do
            read -r -p 'Select [1]: ' language_answer </dev/tty || language_answer=1
            case "$language_answer" in
                ''|1|en) INTERFACE_LANGUAGE=en; break ;;
                2|ru) INTERFACE_LANGUAGE=ru; break ;;
                *) echo 'Choose 1 (en) or 2 (ru).' ;;
            esac
        done
    fi
fi

# Reject unsupported kernel installation before building or deploying clients.
if [ "$INSTALL_KERNEL" -eq 1 ] || [ -n "$KERNEL_BUNDLE" ]; then
    if ! command -v python3 >/dev/null; then
        apt-get "${APT_OPTS[@]}" update
        apt-get "${APT_OPTS[@]}" install -y --no-install-recommends python3 ca-certificates
    fi
    python3 "$HERE/tools/install-release-kernel.py" --check
fi

# ---- packages -------------------------------------------------------------------------------
step "Installing packages"
if [ "$BINARY" -eq 1 ]; then
    echo "prebuilt binary: no build packages needed, only the run-time libraries (installed with the binary)"
else
    [ -f "$HERE/packages.txt" ] || die "$HERE/packages.txt not found: this is not a complete sysdvr-lite checkout"
    mapfile -t PACKAGES < <(grep -vE '^[[:space:]]*(#|$)' "$HERE/packages.txt")
    [ "${#PACKAGES[@]}" -gt 0 ] || die "$HERE/packages.txt lists no packages"
    MISSING=()
    for package in "${PACKAGES[@]}"; do
        if [ "$(dpkg-query -W -f='${db:Status-Status}' "$package" 2>/dev/null || true)" != installed ]; then
            MISSING+=("$package")
        fi
    done
    if [ "${#MISSING[@]}" -gt 0 ]; then
        apt-get "${APT_OPTS[@]}" update
        apt-get "${APT_OPTS[@]}" install -y --no-install-recommends "${MISSING[@]}"
    else
        echo "all packages are installed"
    fi
fi

# ---- CMA ------------------------------------------------------------------------------------
REBOOT_NEEDED=0
if [ "$SET_CMA" -eq 1 ]; then
    step "Setting the CMA pool to 128 MB"
    if [ ! -f "$ENV_FILE" ] && [ "$FORCE" -eq 1 ]; then echo "warning: $ENV_FILE not found, the CMA pool is left alone (the decoder needs about 128 MB of it)"; SET_CMA=0; fi
fi
if [ "$SET_CMA" -eq 1 ]; then
    [ -f "$ENV_FILE" ] || die "$ENV_FILE not found"
    if grep -Eq '^extraargs=.*\bcma=' "$ENV_FILE"; then
        if grep -Eq '^extraargs=.*\bcma=128M\b' "$ENV_FILE"; then
            echo "already set"
        else
            [ -f "$ENV_FILE.sysdvr-lite.bak" ] || cp "$ENV_FILE" "$ENV_FILE.sysdvr-lite.bak"
            sed -i -E '/^extraargs=/ s/\bcma=[0-9]+[MmKkGg]?/cma=128M/' "$ENV_FILE"
            REBOOT_NEEDED=1
        fi
    else
        [ -f "$ENV_FILE.sysdvr-lite.bak" ] || cp "$ENV_FILE" "$ENV_FILE.sysdvr-lite.bak"
        if grep -q '^extraargs=' "$ENV_FILE"; then
            sed -i '/^extraargs=/ s/$/ cma=128M/' "$ENV_FILE"
        else
            echo 'extraargs=cma=128M' >> "$ENV_FILE"
        fi
        REBOOT_NEEDED=1
    fi
    [ ! -f "$ENV_FILE.sysdvr-lite.bak" ] || echo "backup: $ENV_FILE.sysdvr-lite.bak"
fi

# ---- display mode of the kernel -------------------------------------------------------------
if [ -n "$VIDEO_MODE" ]; then
    step "Setting the display mode of the kernel ($VIDEO_MODE)"
    [ -f "$ENV_FILE" ] || die "$ENV_FILE not found"
    OLD_ARGS="$(grep '^extraargs=' "$ENV_FILE" || true)"
    NEW_ARGS="$(printf '%s\n' "$OLD_ARGS" | sed -E 's/ ?video=HDMI-A-1:[^ ]*//g; s/^extraargs= +/extraargs=/')"
    if [ "$VIDEO_MODE" != off ]; then
        [ -n "$NEW_ARGS" ] || NEW_ARGS="extraargs="
        case "$NEW_ARGS" in extraargs=) NEW_ARGS="extraargs=video=HDMI-A-1:$VIDEO_MODE" ;; *) NEW_ARGS="$NEW_ARGS video=HDMI-A-1:$VIDEO_MODE" ;; esac
    fi
    if [ "$NEW_ARGS" = "$OLD_ARGS" ]; then
        echo "already set"
    else
        [ -f "$ENV_FILE.sysdvr-lite.bak" ] || cp "$ENV_FILE" "$ENV_FILE.sysdvr-lite.bak"
        if [ -n "$OLD_ARGS" ]; then
            grep -v '^extraargs=' "$ENV_FILE" > "$ENV_FILE.new" || true
            [ -z "$NEW_ARGS" ] || printf '%s\n' "$NEW_ARGS" >> "$ENV_FILE.new"
            cat "$ENV_FILE.new" > "$ENV_FILE"; rm -f "$ENV_FILE.new"
        else
            printf '%s\n' "$NEW_ARGS" >> "$ENV_FILE"
        fi
        REBOOT_NEEDED=1
    fi
fi

# ---- build and install ----------------------------------------------------------------------
if [ "$BINARY" -eq 1 ]; then
    step "Installing the prebuilt binary"
    "$HERE/tools/fetch-binary.sh" --stage-only ${BINARY_SRC:+"$BINARY_SRC"}
else
    step "Building"
    BUILD_DIR="$HERE/build"
    cmake -S "$HERE" -B "$BUILD_DIR" -G Ninja -DCMAKE_BUILD_TYPE=Release
    cmake --build "$BUILD_DIR"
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
# ---- service --------------------------------------------------------------------------------
step "Staging service configuration"
if [ "$BINARY" -eq 0 ]; then install -m 755 "$HERE/build/sysdvr-lite" "$DOCK_BUILD/sysdvr-lite"; fi
OPTS_FILE="$DOCK_BUILD/sysdvr-lite.defaults"
rm -f "$OPTS_FILE"
if [ -f /etc/default/sysdvr-lite ]; then cp /etc/default/sysdvr-lite "$OPTS_FILE"; fi
# The options live in a file, so they can be changed without touching the unit (see the README)
if [ "$OPTS_GIVEN" -eq 1 ] || [ ! -f "$OPTS_FILE" ]; then
    cat > "$OPTS_FILE" <<OPTS
# Options of the sysdvr-lite service (all options: sysdvr-lite --help).
# After editing: sudo systemctl restart sysdvr-lite
SYSDVR_OPTS="--decoder $DECODER --drm --audio-device $AUDIO_DEVICE$NOTICE_OPT"
OPTS
else
    echo "keeping the options in $OPTS_FILE"
fi
sysdvr_set_language "$OPTS_FILE" "$INTERFACE_LANGUAGE"
EXEC="/usr/local/bin/sysdvr-lite $(sed -n 's/^SYSDVR_OPTS="\(.*\)"$/\1/p' "$OPTS_FILE")"
step "Enabling automatic USB source selection"
sh "$HERE/dock/deploy.sh" "$DOCK_BUILD" "$DOCK_VIDEO_MODE"
if [ "$BINARY" -eq 1 ]; then touch "$HERE/.binary-install"; else rm -f "$HERE/.binary-install"; fi
if [ "$INSTALL_KERNEL" -eq 1 ] || [ -n "$KERNEL_BUNDLE" ]; then
    python3 "$HERE/tools/install-release-kernel.py" ${KERNEL_BUNDLE:+"$KERNEL_BUNDLE"}
    REBOOT_NEEDED=1
fi

# ---- summary --------------------------------------------------------------------------------
step "Done"
[ -e /dev/video0 ] || echo "warning: /dev/video0 not found, the hardware decoder (cedrus) is not available; use --decoder ffmpeg"
echo "Service:   sysdvr-dock (enabled, starts at boot)"
echo "Command:   $EXEC"
echo "Source:    $HERE   (update later with: sudo $HERE/update.sh)"
echo "Logs:      journalctl -u sysdvr-dock -u sysdvr-dock-frametap -u sysdvr-lite -f"
if [ "$REBOOT_NEEDED" -eq 1 ]; then
    echo
    echo "The kernel settings changed: reboot now to apply them:  sudo reboot"
else
    echo "Plug in the Switch (SysDVR or Frame Tap in USB mode), the picture should appear on the HDMI display."
fi
}

main "$@"
