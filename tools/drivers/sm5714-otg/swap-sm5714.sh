# M52, run in TWRP: sh swap-sm5714.sh install <new file> | rollback
# Replaces ONLY SM5714Pmic.sys on the Windows partition. No ntfsfix/fsck; an unclean volume is not written.
# Rollback: the original driver does not start with the DSDT that has the MUIC resource. Flash the previous UEFI first.
DEV=/dev/block/sda36; M=/tmp/m52otg; BK=/external_sd/Win11/backups/otg-20261210; B=$BK/SM5714Pmic.sys.orig
F=Windows/System32/drivers/SM5714Pmic.sys
OLD=d2bc4f82f361149e642133aefc93df8db0cbafac4b8ad902aa488b1daa3a1b2d; V1=5c9cc13eb12baa1e5c424e6ae6f510ce99244139f4f5af01d67f4167e4622eb5; NEW=7ccffec3e553756bc011506fa6492e76aad9dcb5c531faee4e92cfc759c516db
h() { sha256sum "$1" | cut -d' ' -f1; }
die() { echo "ABORT: $1"; cd /; mount | grep -q " $M " && umount $M; exit 1; }
mnt() { mount.ntfs -o $1 $DEV $M; mount | grep "^$DEV " | grep -q "($2,"; }
case "$1" in install) SRC=$2; FROM="$OLD $V1"; TO=$NEW;; rollback) SRC=$B; FROM="$V1 $NEW"; TO=$OLD;; *) echo "usage: install <file> | rollback"; exit 2;; esac
grep -q " /external_sd " /proc/mounts || die "SD card is not mounted"
mount | grep -q "^$DEV " && die "sda36 is already mounted"
[ "$(h $SRC)" = $TO ] || die "source file hash"
mkdir -p $M $BK || die mkdir
mnt ro ro || die "ro mount"
CUR=$(h $M/$F); case " $FROM " in *" $CUR "*) ;; *) die "unexpected current driver $CUR";; esac
cp $M/$F /tmp/otg.cur; [ "$(h /tmp/otg.cur)" = $CUR ] || die "copy of the current driver"
[ -e $B ] || { [ $CUR = $OLD ] && cp $M/$F $B; sync; }; [ "$(h $B)" = $OLD ] || die "backup bad"; echo BACKUP_OK
umount $M || die umount
mnt rw,noatime,norecover rw || die "volume not clean or rw mount failed, nothing written"
cat $SRC > $M/$F; sync
if [ "$(h $M/$F)" = $TO ]; then echo WRITE_OK; else cat /tmp/otg.cur > $M/$F; sync; [ "$(h $M/$F)" = $CUR ] && die "write bad, previous file restored"; die "WRITE BAD AND RESTORE BAD"; fi
umount $M || die umount
sync; echo 3 > /proc/sys/vm/drop_caches
mnt ro ro || die "ro remount"
echo "now $(h $M/$F)"; ls -l $M/$F; umount $M && echo "UNMOUNTED DONE"
