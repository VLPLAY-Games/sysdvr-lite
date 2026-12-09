#!/bin/sh
# Transactionally install the dock clients; retain the 2.0.0 path for unit compatibility.
set -eu
[ "$(id -u)" = 0 ] || { echo 'Run as root.' >&2; exit 1; }
base=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
build=${1:?usage: deploy.sh BUILD_DIR [preserve|nv12|gpu]}
mode=${2:-preserve}
case "$mode" in preserve|nv12|gpu) ;; *) echo 'Invalid dock video mode' >&2; exit 2;; esac
root=${SYSDVR_DEPLOY_ROOT:-}
prefix=$root/opt/sysdvr-dock-2.0.0
for binary in sysdvr-lite frame-tap-video dock-waiting; do test -x "$build/$binary"; done

python3 -c 'import ast,sys; ast.parse(open(sys.argv[1]).read())' "$base/source_manager.py"
systemd-analyze verify "$base"/systemd/*.service "$base/../tools/sysdvr-lite.service"
# Stage before stopping workers, including when the source equals installed bin.
stage=$(mktemp -d "$root"/opt/sysdvr-dock-stage.XXXXXX)
for binary in sysdvr-lite frame-tap-video dock-waiting; do install -m 755 "$build/$binary" "$stage/$binary"; done
if [ -f "$build/sysdvr-lite.defaults" ]; then cp "$build/sysdvr-lite.defaults" "$stage/sysdvr-lite.defaults"; fi
backup=$(mktemp -d "$root"/opt/sysdvr-dock-backup.XXXXXX)
paths="$root/usr/local/bin/sysdvr-lite $root/etc/systemd/system/sysdvr-lite.service $root/etc/default/sysdvr-lite $prefix/bin/frame-tap-video $prefix/bin/dock-waiting $prefix/source_manager.py $prefix/VERSION $root/etc/default/sysdvr-dock"
experiment=$root/etc/systemd/system/sysdvr-dock-frametap.service.d/nv12.conf
migrate=0
if [ -f "$experiment" ] && grep -q '^ExecStart=/opt/sysdvr-pipeline-experiment/build/frame-tap-video --continuous$' "$experiment"; then
    migrate=1
    paths="$paths $experiment"
    if [ "$mode" = preserve ] && [ ! -f "$root/etc/default/sysdvr-dock" ] && grep -q '^Environment=SFT_DIRECT_NV12=1$' "$experiment"; then mode=nv12; fi
fi
for unit in "$base"/systemd/*.service; do paths="$paths $root/etc/systemd/system/$(basename "$unit")"; done
for path in $paths; do
    if [ -e "$path" ]; then mkdir -p "$backup$(dirname "$path")"; cp -p "$path" "$backup$path"; fi
done
previous=none
if systemctl is-active --quiet sysdvr-dock.service; then previous=sysdvr-dock.service
elif systemctl is-active --quiet sysdvr-lite.service; then previous=sysdvr-lite.service; fi
legacy_enabled=0
if systemctl is-enabled --quiet sysdvr-lite.service; then legacy_enabled=1; fi
manager_enabled=0
if systemctl is-enabled --quiet sysdvr-dock.service; then manager_enabled=1; fi
changed=0
committed=0
cleanup() {
    rc=$?
    trap - EXIT HUP INT TERM
    if [ "$changed" = 1 ] && [ "$committed" != 1 ]; then
        echo 'Dock deployment failed; restoring previous files.' >&2
        systemctl stop sysdvr-dock.service sysdvr-dock-frametap.service sysdvr-dock-waiting.service sysdvr-lite.service || true
        for path in $paths; do
            if [ -e "$backup$path" ]; then cp -p "$backup$path" "$path"; else rm -f "$path"; fi
        done
        systemctl daemon-reload || true
        if [ "$legacy_enabled" = 1 ]; then systemctl enable sysdvr-lite.service || true; fi
        if [ "$manager_enabled" != 1 ]; then systemctl disable sysdvr-dock.service || true; fi
        if [ "$previous" != none ]; then systemctl start "$previous" || true; fi
    fi
    rm -rf "$stage"
    if [ "$committed" = 1 ] || [ "$changed" = 0 ]; then rm -rf "$backup"; else echo "Recovery files retained: $backup" >&2; fi
    exit "$rc"
}
trap cleanup EXIT
trap 'exit 130' HUP INT TERM
systemctl daemon-reload
changed=1
for unit in sysdvr-dock.service sysdvr-dock-frametap.service sysdvr-dock-waiting.service sysdvr-lite.service; do
    if systemctl cat "$unit" >/dev/null 2>&1; then systemctl stop "$unit"; fi
done
install -d "$prefix/bin" "$root/usr/local/bin" "$root/etc/default" "$root/etc/systemd/system"
install -m 755 "$stage/sysdvr-lite" "$root/usr/local/bin/sysdvr-lite.new"
mv -f "$root/usr/local/bin/sysdvr-lite.new" "$root/usr/local/bin/sysdvr-lite"
install -m 644 "$base/../tools/sysdvr-lite.service" "$root/etc/systemd/system/sysdvr-lite.service"
if [ -f "$stage/sysdvr-lite.defaults" ]; then
    install -m 644 "$stage/sysdvr-lite.defaults" "$root/etc/default/sysdvr-lite"
fi
for binary in frame-tap-video dock-waiting; do
    install -m 755 "$stage/$binary" "$prefix/bin/$binary.new"
    mv -f "$prefix/bin/$binary.new" "$prefix/bin/$binary"
done
install -m 644 "$base/source_manager.py" "$prefix/source_manager.py"
install -m 644 "$base"/systemd/*.service "$root/etc/systemd/system/"
sh "$base/video-mode.sh" "$mode"
if [ "$migrate" = 1 ]; then rm -f "$experiment"; fi
# The historical installation directory is an ABI path, not the release number.
printf '2.1.1\n' > "$prefix/VERSION"
systemctl daemon-reload
systemctl disable sysdvr-lite.service
systemctl enable sysdvr-dock.service
systemctl restart sysdvr-dock.service
# A live manager alone is insufficient: require a ready worker whose PID
# stays unchanged. Notify workers become active only after display/GPU setup.
healthy=0
last_worker=""
last_pid=""
stable=0
attempt=0
while [ "$attempt" -lt 20 ]; do
    attempt=$((attempt+1))
    systemctl is-active --quiet sysdvr-dock.service || break
    worker=""
    for candidate in sysdvr-dock-waiting.service sysdvr-dock-frametap.service sysdvr-lite.service; do
        if systemctl is-active --quiet "$candidate"; then worker=$candidate; break; fi
    done
    pid=""
    if [ -n "$worker" ]; then pid=$(systemctl show --property=MainPID --value "$worker"); fi
    if [ -n "$worker" ] && [ "${pid:-0}" != 0 ]; then
        if [ "$worker" = "$last_worker" ] && [ "$pid" = "$last_pid" ]; then stable=$((stable+1)); else stable=1; fi
        if [ "$stable" -ge 3 ]; then healthy=1; break; fi
    else stable=0; fi
    last_worker=$worker;last_pid=$pid
    sleep 1
done
[ "$healthy" = 1 ] || { echo 'No stable ready dock worker; rolling back.' >&2; exit 1; }
committed=1
echo 'Dock clients installed. Kernel and boot configuration were not changed.'
