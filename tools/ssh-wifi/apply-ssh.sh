#!/bin/bash
# SSH over Wi-Fi for Windows on M52: writes C:\m52tcm\ssh\* and install.cmd v20 from TWRP (adb). Run on the Linux PC, phone in TWRP.
# Backup of install.cmd v19 -> /external_sd/Win11/backups/install-v19-before-ssh-20261204. Rollback: copy it back to C:\m52tcm\install.cmd.
set -eu
cd "$(dirname "$0")"
A=${ADB_SERIAL:-}
sha256sum -c SHA256SUMS
[ "$(adb ${A:+-s $A} get-state)" = recovery ] || { echo "phone is not in TWRP"; exit 1; }
adb ${A:+-s $A} shell 'rm -rf /tmp/m52ssh; mkdir -p /tmp/m52ssh/ssh'
adb ${A:+-s $A} push install.cmd SHA256SUMS /tmp/m52ssh/ >/dev/null
adb ${A:+-s $A} push ssh/. /tmp/m52ssh/ssh/ >/dev/null
adb ${A:+-s $A} shell 'set -e
cd /tmp/m52ssh; sha256sum -c SHA256SUMS
if mount | grep -q sda36; then echo "sda36 is already mounted, unmount it first"; exit 1; fi
mkdir -p /tmp/m52rw
mount.ntfs -o rw /dev/block/sda36 /tmp/m52rw 2>/dev/null || true
if ! mount | grep -q "sda36.*rw"; then echo "RW mount failed (NTFS dirty?): run fsck.ntfs -d /dev/block/sda36 and retry"; exit 1; fi
M=/tmp/m52rw/m52tcm
B=/external_sd/Win11/backups/install-v19-before-ssh-20261204
if [ ! -f $B/install.cmd ]; then mkdir -p $B; cp $M/install.cmd $B/install.cmd; (cd $B && sha256sum install.cmd > SHA256SUMS); fi
echo "backup:"; (cd $B && sha256sum -c SHA256SUMS)
mkdir -p $M/ssh
cp /tmp/m52ssh/ssh/* $M/ssh/
cp /tmp/m52ssh/install.cmd $M/install.cmd
sync
echo "verify on Windows partition:"; (cd $M && sha256sum -c /tmp/m52ssh/SHA256SUMS)
cd /; umount /tmp/m52rw; echo "UNMOUNTED, done"'
