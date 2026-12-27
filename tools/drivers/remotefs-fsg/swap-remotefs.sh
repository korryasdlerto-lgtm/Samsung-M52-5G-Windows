# M52, run in TWRP: sh swap-remotefs.sh install <new file> | rollback
# Replaces ONLY qcremotefs7280.sys on the Windows partition. No ntfsfix/fsck; an unclean volume is not written.
DEV=/dev/block/sda36; M=/tmp/m52rfs; BK=/external_sd/Win11/backups/remotefs-fsg-20261210; B=$BK/qcremotefs7280.sys.orig
F=Windows/System32/DriverStore/FileRepository/qcremotefs7280.inf_arm64_3265c51a2d287a6e/qcremotefs7280.sys
OLD=29ceec58b80c817fa276dbf85e063f4a94f76f1f16aa3c8aba3e17f21e7984c9; NEW=fbb2a7c2d3e96d3bc6451c7ba7760e1358eccfaaeb0b226b3ec7cbe6527e3f1c
h() { sha256sum "$1" | cut -d' ' -f1; }
die() { echo "ABORT: $1"; cd /; mount | grep -q " $M " && umount $M; exit 1; }
mnt() { mount.ntfs -o $1 $DEV $M; mount | grep "^$DEV " | grep -q "($2,"; }
case "$1" in install) SRC=$2; FROM=$OLD; TO=$NEW;; rollback) SRC=$B; FROM=$NEW; TO=$OLD;; *) echo "usage: install <file> | rollback"; exit 2;; esac
grep -q " /external_sd " /proc/mounts || die "SD card is not mounted"
mount | grep -q "^$DEV " && die "sda36 is already mounted"
[ "$(h $SRC)" = $TO ] || die "source file hash"
mkdir -p $M $BK || die mkdir
mnt ro ro || die "ro mount"
[ "$(h $M/$F)" = $FROM ] || die "unexpected current driver $(h $M/$F)"
if [ $1 = install ]; then [ -e $B ] || cp $M/$F $B; sync; [ "$(h $B)" = $OLD ] || die "backup bad"; echo BACKUP_OK; else cp $M/$F /tmp/rfs.cur; fi
umount $M || die umount
mnt rw,noatime,norecover rw || die "volume not clean or rw mount failed, nothing written"
cat $SRC > $M/$F; sync
if [ "$(h $M/$F)" = $TO ]; then echo WRITE_OK; else [ $1 = install ] && cat $B > $M/$F || cat /tmp/rfs.cur > $M/$F; sync; [ "$(h $M/$F)" = $FROM ] && die "write bad, previous file restored"; die "WRITE BAD AND RESTORE BAD"; fi
umount $M || die umount
sync; echo 3 > /proc/sys/vm/drop_caches
mnt ro ro || die "ro remount"
echo "now $(h $M/$F)"; ls -l $M/$F; umount $M && echo "UNMOUNTED DONE"
