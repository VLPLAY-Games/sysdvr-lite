#!/bin/sh
# Explicit development deployment; the released installer remains unchanged.
set -eu
if [ "$(id -u)" != 0 ]; then echo "Run as root on the dock." >&2; exit 1; fi
base=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
build=${1:-"$base/../build/frame-tap"}
for binary in frame-tap-video dock-waiting; do
    test -x "$build/$binary"
done
test -x /usr/local/bin/sysdvr-lite
command -v python3 >/dev/null
prefix=/opt/sysdvr-dock-2.0.0
install -d "$prefix/bin"
install -m 755 "$build/frame-tap-video" "$build/dock-waiting" "$prefix/bin/"
install -m 644 "$base/source_manager.py" "$prefix/source_manager.py"
install -m 644 "$base"/systemd/*.service /etc/systemd/system/
systemd-analyze verify /etc/systemd/system/sysdvr-dock.service /etc/systemd/system/sysdvr-dock-frametap.service /etc/systemd/system/sysdvr-dock-waiting.service
systemctl daemon-reload
# Keep the released unit and configuration intact, but let the manager select
# it on USB detection rather than racing it for DRM at boot.
systemctl disable sysdvr-lite.service
systemctl enable sysdvr-dock.service
if ! systemctl restart sysdvr-dock.service; then
    systemctl disable --now sysdvr-dock.service || true
    systemctl enable --now sysdvr-lite.service
    exit 1
fi
echo "Dock manager enabled. Rollback:"
echo "systemctl disable --now sysdvr-dock.service; systemctl enable --now sysdvr-lite.service"
