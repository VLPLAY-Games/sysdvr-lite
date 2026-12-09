#!/usr/bin/env bash
# Raspberry Pi Zero 2 W: standalone source installer for the experimental branch.
# curl -fsSL https://raw.githubusercontent.com/VLPLAY-Games/sysdvr-lite/feature/rpi-zero-2w/install-rpi.sh | sudo bash -s -- --language en
main() {
    set -euo pipefail
    [ "$(id -u)" = 0 ] || { echo 'Run as root (sudo).' >&2; exit 1; }
    local model checkout=/opt/sysdvr-lite-rpi local_root='' archive staging previous=''
    model=$(tr -d '\0' < /proc/device-tree/model)
    [[ "$model" == *'Raspberry Pi Zero 2 W'* ]] && [ "$(uname -m)" = aarch64 ] && [ -f /etc/rpi-issue ] || {
        echo 'Requires Raspberry Pi Zero 2 W and Raspberry Pi OS Lite 64-bit.' >&2; exit 1;
    }
    [ "$(findmnt -no FSTYPE /)" != overlay ] || { echo 'Disable read-only root and reboot first.' >&2; exit 1; }
    local args=()
    while [ $# -gt 0 ]; do
        case "$1" in
            --dir) checkout=${2:?missing directory}; shift 2 ;;
            --language) args+=("$1" "${2:?missing language}"); shift 2 ;;
            --update|--offline|--yes|-y) args+=("$1"); shift ;;
            -h|--help) echo 'sudo bash install-rpi.sh [--dir PATH] [--language en|ru] [--offline] [--update]'; return ;;
            *) echo "Unknown option: $1" >&2; exit 2 ;;
        esac
    done
    if [ -f "${BASH_SOURCE[0]:-}" ]; then
        local_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
    fi
    if [ -n "$local_root" ] && [ -f "$local_root/platforms/rpi-zero-2w/install.sh" ]; then
        exec bash "$local_root/platforms/rpi-zero-2w/install.sh" "${args[@]}"
    fi
    [[ "$checkout" == /* && "$checkout" != / && "$checkout" != /opt && "$checkout" != /home ]] || {
        echo '--dir must be an absolute dedicated installation directory.' >&2; exit 2;
    }
    for arg in "${args[@]}"; do
        [ "$arg" != --offline ] || { echo 'Offline mode needs an extracted source checkout. Run its install-rpi.sh locally.' >&2; exit 1; }
    done
    command -v curl >/dev/null || { apt-get update; apt-get install -y --no-install-recommends ca-certificates curl; }
    staging=$(mktemp -d)
    local cleanup
    printf -v cleanup 'rm -rf -- %q' "$staging"
    trap "$cleanup" EXIT
    archive=$staging/source.tar.gz
    curl --fail --location --retry 3 --connect-timeout 20 --speed-limit 1024 --speed-time 90 \
        https://codeload.github.com/VLPLAY-Games/sysdvr-lite/tar.gz/refs/heads/feature/rpi-zero-2w -o "$archive"
    tar -mxzf "$archive" -C "$staging"
    local source=$staging/sysdvr-lite-feature-rpi-zero-2w
    [ -f "$source/platforms/rpi-zero-2w/install.sh" ] || { echo 'Invalid source archive.' >&2; exit 1; }
    if [ -e "$checkout" ]; then
        previous=$checkout.before-$(date +%Y%m%d-%H%M%S)-$$
        mv -- "$checkout" "$previous"
    fi
    mkdir -p -- "$(dirname -- "$checkout")"
    mv -- "$source" "$checkout"
    if bash "$checkout/platforms/rpi-zero-2w/install.sh" "${args[@]}"; then
        echo 'Source and installed clients updated.'
    else
        local status=$?
        if [ -n "$previous" ]; then
            mv -- "$checkout" "$checkout.failed-$$"
            mv -- "$previous" "$checkout"
            echo 'Previous source directory restored.' >&2
        fi
        return "$status"
    fi
}
main "$@"
