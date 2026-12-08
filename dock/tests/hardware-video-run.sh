#!/bin/bash
# Explicit hardware diagnostic: one USB/audio session, GPU -> NV12 -> GPU -> NV12.
# Not part of CTest, installation, startup or normal updating.
# Usage (root): hardware-video-run.sh ABSOLUTE_EXPERIMENTAL_BINARY OUTPUT_DIRECTORY
# Optional: AB_SECONDS=120 SOAK_SECONDS=600
set -euo pipefail
binary=${1:?absolute experimental frame-tap-video path required}
out=${2:?new output directory required}
ab=${AB_SECONDS:-120}
soak=${SOAK_SECONDS:-600}
[[ $(id -u) == 0 && "$binary" == /* && -x "$binary" ]]
[[ "$ab" =~ ^[0-9]+$ && "$soak" =~ ^[0-9]+$ ]]
(( ab >= 30 && ab <= 600 && soak >= 60 && soak <= 3600 ))
[[ $(uname -r) == 6.18.57-nv12-exp3 ]]
[[ $(tr -d '\0' </proc/device-tree/model) == *"Orange Pi Zero 2W"* ]]
systemctl is-active --quiet sysdvr-dock.service
[[ ! -e "$out" ]] # Never overwrite earlier evidence.
mkdir -p "$out"
exec >"$out/controller.log" 2>&1
worker=
passed=0
restore() {
    trap - EXIT TERM INT
    if [[ -n "$worker" ]] && kill -0 "$worker" 2>/dev/null; then
        kill -TERM "$worker"
        wait "$worker" || true
    fi
    if (( ! passed )); then echo interrupted >"$out/phase"; fi
    systemctl start sysdvr-dock.service
}
trap restore EXIT
trap 'exit 130' TERM INT
uname -a >"$out/kernel.txt"
sha256sum "$binary" >"$out/client.sha256"
systemctl stop sysdvr-dock.service sysdvr-dock-frametap.service sysdvr-dock-waiting.service
sleep 8 # Allow console capture shutdown before requesting a new keyframe.
env SYSDVR_DOCK_HANDOFF=1 SYSDVR_LATENCY=1 SFT_PARALLEL=0 SFT_DIRECT_NV12=0 \
    "$binary" "$((3*ab+soak+120))" >"$out/combined.log" 2>&1 &
worker=$!
echo "$worker" >"$out/pid"
# Count measurement only after real frames arrive, not EGL/USB startup.
ready=0
for ((i=0;i<30;i++)); do
    kill -0 "$worker"
    if grep -q 'video interval:.*fps=' "$out/combined.log"; then ready=1; break; fi
    sleep 1
done
(( ready ))
for phase in gpu-before nv12 gpu-after soak-nv12; do
    [[ "$phase" == gpu-before ]] || kill -USR2 "$worker"
    echo "$phase" >"$out/phase"
    printf '%s %s monotonic=' "$(date --iso-8601=seconds)" "$phase" >>"$out/phases.log"
    cat /proc/uptime >>"$out/phases.log"
    seconds=$ab; [[ "$phase" != soak-nv12 ]] || seconds=$soak
    for ((i=0;i<seconds;i+=5)); do
        kill -0 "$worker"
        printf '%s %s ' "$(date +%s)" "$phase" >>"$out/health.log"
        tr '\n' ' ' </sys/class/thermal/thermal_zone0/temp >>"$out/health.log"
        cat "/proc/$worker/stat" >>"$out/health.log"
        grep -E 'MemAvailable|CmaFree' /proc/meminfo >>"$out/health.log"
        cat /proc/asound/card*/pcm*p/sub*/status >>"$out/alsa.log" 2>/dev/null || true
        sleep 5
    done
done
kill -TERM "$worker"
wait "$worker"
worker=
dmesg >"$out/dmesg.log"
# Nonzero errors are an explicit failure; do not accept a log with no stream.
grep -q 'direct NV12 candidate plane=' "$out/combined.log"
! grep -q 'NV12 commit rejected' "$out/combined.log"
grep -q 'failed=0' "$out/combined.log"
grep -q 'underruns=0 write_errors=0' "$out/combined.log"
grep -q 'audio_queue_overflows=0' "$out/combined.log"
passed=1
echo completed >"$out/phase"
