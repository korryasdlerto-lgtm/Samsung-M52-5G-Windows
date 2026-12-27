#!/bin/bash
# Restore the BCD with kernel debugging ON (export made by "bcdedit /export C:\m52tcm\twrp\BCD-debug-on-backup" right
# before "bcdedit /debug off" on 2026-12-05). Phone in TWRP. Windows partition is mounted read-only; only ESP\EFI\Microsoft\Boot\BCD
# is replaced, the current BCD is saved to the microSD first.
set -eu
A=${ADB_SERIAL:-}
[ "$(adb ${A:+-s $A} get-state)" = recovery ] || { echo "phone is not in TWRP"; exit 1; }
adb ${A:+-s $A} shell 'set -e
for m in /tmp/m52ro /tmp/m52esp; do mount | grep -q " $m " && { echo "$m already mounted"; exit 1; }; mkdir -p $m; done
mount.ntfs -o ro /dev/block/sda36 /tmp/m52ro 2>/dev/null || true
mount | grep -q " /tmp/m52ro " || { echo "cannot mount Windows read-only"; exit 1; }
cp /tmp/m52ro/m52tcm/twrp/BCD-debug-on-backup /tmp/BCD.new
umount /tmp/m52ro
[ "$(stat -c %s /tmp/BCD.new)" -gt 8192 ] || { echo "backup too small"; exit 1; }
head -c 4 /tmp/BCD.new | grep -q regf || { echo "backup is not a registry hive"; exit 1; }
mount -t vfat -o rw /dev/block/sda35 /tmp/m52esp
B=/tmp/m52esp/EFI/Microsoft/Boot/BCD
[ -f $B ] || { umount /tmp/m52esp; echo "no BCD on ESP"; exit 1; }
K=/external_sd/Win11/backups/bcd-debug-off-20261205; mkdir -p $K
cp $B $K/BCD && (cd $K && sha256sum BCD > SHA256SUMS) && echo "current BCD saved to $K"
cp /tmp/BCD.new $B && sync
cmp /tmp/BCD.new $B && echo "BCD with debug ON written"
sha256sum $B
umount /tmp/m52esp && echo UNMOUNTED'
