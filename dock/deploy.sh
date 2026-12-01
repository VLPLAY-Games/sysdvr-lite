#!/bin/sh
# Install the 2.0.0 coordinator and its two isolated display clients.
set -eu
[ "$(id -u)" = 0 ] || { echo 'Run as root.' >&2; exit 1; }
base=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
build=${1:?usage: deploy.sh BUILD_DIR}
prefix=/opt/sysdvr-dock-2.0.0
for binary in frame-tap-video dock-waiting; do test -x "$build/$binary"; done
test -x /usr/local/bin/sysdvr-lite
python3 -c 'import ast,sys; ast.parse(open(sys.argv[1]).read())' "$base/source_manager.py"
systemd-analyze verify "$base"/systemd/*.service
install -d "$prefix/bin"
# Stop every possible display owner before replacing files or enabling manager.
for unit in sysdvr-dock.service sysdvr-dock-frametap.service sysdvr-dock-waiting.service sysdvr-lite.service; do
    if systemctl cat "$unit" >/dev/null 2>&1; then systemctl stop "$unit"; fi
done
for binary in frame-tap-video dock-waiting; do
    install -m 755 "$build/$binary" "$prefix/bin/$binary.new"
    mv -f "$prefix/bin/$binary.new" "$prefix/bin/$binary"
done
install -m 644 "$base/source_manager.py" "$prefix/source_manager.py"
install -m 644 "$base"/systemd/*.service /etc/systemd/system/
printf '2.0.0\n' > "$prefix/VERSION"
systemctl daemon-reload
systemctl disable sysdvr-lite.service
systemctl enable sysdvr-dock.service
if ! systemctl restart sysdvr-dock.service; then
    systemctl disable --now sysdvr-dock.service || true
    systemctl enable --now sysdvr-lite.service
    exit 1
fi
sleep 2
systemctl is-active --quiet sysdvr-dock.service
echo 'sysdvr-lite 2.0.0 installed. Logs: journalctl -u sysdvr-dock -u sysdvr-dock-frametap -u sysdvr-lite'
