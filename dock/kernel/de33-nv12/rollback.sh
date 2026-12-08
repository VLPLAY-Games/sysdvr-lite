#!/bin/sh
# Restore only this experiment's boot selection; never remove stock files.
set -eu
BACKUP=/root/sysdvr-nv12-boot-backup
[ -f "$BACKUP/armbianEnv.txt" ]
[ -f /boot/vmlinuz-6.18.57-current-sunxi64 ]
[ -f /boot/uInitrd-6.18.57-current-sunxi64 ]
cp -p "$BACKUP/armbianEnv.txt" /boot/armbianEnv.txt
ln -sfn vmlinuz-6.18.57-current-sunxi64 /boot/Image.nv12-restore
mv -Tf /boot/Image.nv12-restore /boot/Image
ln -sfn uInitrd-6.18.57-current-sunxi64 /boot/uInitrd.nv12-restore
mv -Tf /boot/uInitrd.nv12-restore /boot/uInitrd
rm -f /boot/nv12-experiment-armed
systemctl disable --now sysdvr-nv12-rollback.timer
sync
if [ "${1-}" = --reboot ]; then systemctl reboot; fi
