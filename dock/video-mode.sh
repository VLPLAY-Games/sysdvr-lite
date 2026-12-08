#!/bin/sh
# Persist only the dock video-path preference; never change kernel/boot files.
set -eu
mode=${1:?usage: video-mode.sh preserve|nv12|gpu}
root=${SYSDVR_DEPLOY_ROOT:-}
file=$root/etc/default/sysdvr-dock
case "$mode" in preserve|nv12|gpu) ;; *) echo 'Invalid dock video mode' >&2; exit 2;; esac
if [ "$mode" = preserve ] && [ -f "$file" ]; then exit 0; fi
if [ "$mode" = preserve ]; then
    # Existing installations without this file keep the historical GPU default.
    mode=gpu
fi
value=0; [ "$mode" != nv12 ] || value=1
mkdir -p "$root/etc/default"
tmp=$(mktemp "$root/etc/default/sysdvr-dock.XXXXXX")
trap 'rm -f "$tmp"' EXIT HUP INT TERM
if [ -f "$file" ]; then sed '/^[[:space:]]*SFT_DIRECT_NV12=/d' "$file" >"$tmp"; fi
printf '\n# NV12 is capability-gated; unsupported kernels retain GPU rendering.\nSFT_DIRECT_NV12=%s\n' "$value" >>"$tmp"
chmod 644 "$tmp"
mv -f "$tmp" "$file"
