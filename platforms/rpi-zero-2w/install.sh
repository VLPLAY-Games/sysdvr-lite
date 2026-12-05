#!/usr/bin/env bash
# Run from this branch's checkout on Raspberry Pi OS Lite 64-bit.
# Never use the OPi release binaries or the main install.sh/update.sh on a Pi.
set -euo pipefail
HERE=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
MODE=install
LANGUAGE=""
JOBS=${RPI_BUILD_JOBS:-1}
while [ $# -gt 0 ]; do
    case "$1" in
        --update) MODE=update; shift ;;
        --language) LANGUAGE=${2:?missing language}; shift 2 ;;
        -h|--help) echo 'sudo platforms/rpi-zero-2w/install.sh [--update] [--language en|ru]'; exit 0 ;;
        *) echo "Unknown option: $1" >&2; exit 2 ;;
    esac
done
[ "$(id -u)" = 0 ] || { echo 'Run as root.' >&2; exit 1; }
[ "$(uname -m)" = aarch64 ] || { echo 'Requires Raspberry Pi OS Lite 64-bit.' >&2; exit 1; }
MODEL=$(tr -d '\0' < /proc/device-tree/model)
[[ "$MODEL" == *'Raspberry Pi Zero 2 W'* ]] || { echo "Wrong board: $MODEL" >&2; exit 1; }
[ -f /etc/rpi-issue ] || { echo 'Requires Raspberry Pi OS.' >&2; exit 1; }
[ "$(findmnt -no FSTYPE /)" != overlay ] || { echo 'Disable read-only root and reboot first.' >&2; exit 1; }
[[ "$JOBS" =~ ^[1-4]$ ]] || { echo 'RPI_BUILD_JOBS must be 1..4.' >&2; exit 1; }
case "$LANGUAGE" in ''|en|ru) ;; *) echo 'Language must be en or ru.' >&2; exit 2 ;; esac
CONFIG=/boot/firmware/config.txt
[ -f "$CONFIG" ] || { echo "Missing $CONFIG" >&2; exit 1; }
# Includes can override the settings below; require deliberate preparation.
if grep -Eq '^[[:space:]]*include[[:space:]]' "$CONFIG"; then
    echo 'Boot config includes other files; consolidate it before using this experimental installer.' >&2
    exit 1
fi
if grep -Eq '(^| )modules-load=[^ ]*g_(ether|serial|mass_storage|multi)|(^| )cma=([^ ]*)' /proc/cmdline; then
    echo 'Remove gadget modules-load/custom cma= from cmdline.txt, then reboot first.' >&2
    exit 1
fi
if [ "$MODE" = update ] && [ ! -f /etc/sysdvr-rpi-zero-2w ]; then
    echo 'No Raspberry Pi installation marker; run without --update first.' >&2; exit 1
fi
if [ "$MODE" = install ]; then
    apt-get update
    apt-get install -y --no-install-recommends build-essential cmake ninja-build pkg-config python3 \
        libusb-1.0-0-dev libdrm-dev libegl-dev libgles-dev libgbm-dev libasound2-dev \
        alsa-utils v4l-utils
fi
# Build first: a build failure leaves the installed services intact. Single job
# by default avoids turning a 512 MiB machine into a swap benchmark.
BUILD="$HERE/build/rpi-zero-2w"
cmake -S "$HERE/platforms/rpi-zero-2w" -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build "$BUILD" --parallel "$JOBS"
python3 "$HERE/platforms/rpi-zero-2w/prepare_boot.py" "$CONFIG" --write
printf 'bcm2835-codec\n' > /etc/modules-load.d/sysdvr-rpi.conf
PREFIX=/opt/sysdvr-dock-2.0.0
for unit in sysdvr-dock sysdvr-lite sysdvr-dock-frametap sysdvr-dock-waiting; do
    if systemctl cat "$unit.service" >/dev/null 2>&1; then systemctl stop "$unit.service"; fi
done
install -d "$PREFIX/bin" /usr/local/bin /etc/default
install -m 755 "$BUILD/sysdvr-lite" /usr/local/bin/sysdvr-lite
for bin in frame-tap-video dock-waiting; do install -m 755 "$BUILD/dock/$bin" "$PREFIX/bin/$bin"; done
install -m 644 "$HERE/dock/source_manager.py" "$PREFIX/source_manager.py"
install -m 755 "$HERE/platforms/rpi-zero-2w/detect_devices.py" "$PREFIX/rpi-detect-devices.py"
install -m 644 "$HERE/tools/sysdvr-lite.service" /etc/systemd/system/
install -m 644 "$HERE/dock/systemd/"*.service /etc/systemd/system/
# Boot-time detection runs before the coordinator and each child reads its
# generated file. card0 may be simpledrm and ALSA card ordering can change.
cat > /etc/systemd/system/sysdvr-rpi-devices.service <<UNIT
[Unit]
Description=Resolve Raspberry Pi dock devices
After=systemd-udev-trigger.service sound.target
Before=sysdvr-dock.service
[Service]
Type=oneshot
ExecStart=/usr/bin/python3 $PREFIX/rpi-detect-devices.py --output /run/sysdvr-rpi.env
RemainAfterExit=yes
UNIT
install -d /etc/systemd/system/sysdvr-dock.service.d
cat > /etc/systemd/system/sysdvr-dock.service.d/rpi.conf <<'UNIT'
[Unit]
Requires=sysdvr-rpi-devices.service
After=sysdvr-rpi-devices.service
[Service]
EnvironmentFile=/run/sysdvr-rpi.env
UNIT
for unit in sysdvr-lite sysdvr-dock-frametap sysdvr-dock-waiting; do
    install -d "/etc/systemd/system/$unit.service.d"
    cat > "/etc/systemd/system/$unit.service.d/rpi.conf" <<'UNIT'
[Unit]
Requires=sysdvr-rpi-devices.service
After=sysdvr-rpi-devices.service
[Service]
EnvironmentFile=/run/sysdvr-rpi.env
UNIT
done
. "$HERE/tools/language.sh"
if [ -z "$LANGUAGE" ]; then
    LANGUAGE=$(sysdvr_get_language /etc/default/sysdvr-lite)
fi
sysdvr_set_language /etc/default/sysdvr-lite "$LANGUAGE"
printf '%s\n' "$HERE" > /etc/sysdvr-rpi-zero-2w
printf '2.0.0-rpi-experimental\n' > "$PREFIX/VERSION"
systemctl daemon-reload
# A late tty1 getty resets KD_GRAPHICS and replaces the dock with fbcon.
# This appliance uses SSH for administration; other virtual terminals remain available.
systemctl disable --now getty@tty1.service
systemctl mask getty@tty1.service
systemctl disable sysdvr-lite.service
systemctl enable sysdvr-dock.service
# A first install requires the reboot to load KMS / firmware memory / host USB.
if [ "$MODE" = update ]; then
    systemctl restart sysdvr-rpi-devices.service
    systemctl restart sysdvr-dock.service
fi
echo 'Experimental Raspberry Pi port installed. Reboot before first use.'
echo 'Use a powered micro-USB OTG host adapter; HDMI audio; game profile <=1080p30.'
