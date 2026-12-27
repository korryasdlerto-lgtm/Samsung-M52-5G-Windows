
# M52, run in TWRP: sh swap-qcsensors.sh install <new file> | rollback
# Replaces ONLY qcSensors.dll (light sensor fix v2) in the Windows DriverStore. No ntfsfix/fsck; an unclean volume is not written.
# install works over the original or v1, rollback always restores the original.
DEV=/dev/block/sda36; M=/tmp/m52sns; BK=/external_sd/Win11/backups/sensors-20261210; B=$BK/qcSensors.dll.orig
F=Windows/System32/DriverStore/FileRepository/qcsensors.inf_arm64_c996af593191838e/qcSensors.dll
OLD=41fefa9c395fa9fd8284fccd09437085d40b204c5ff3c058d52eaf2f54a807ad; V1=e3e0c7e727ef1d58b9befabff416d41feba8f8d2cf0e8cd306357d8941b3d05c
NEW=6df845eaca9c3bcc2a96f861f1e55fd7010186445a3f5870c7beb79b26b47854
h() { sha256sum "$1" | cut -d' ' -f1; }
die() { echo "ABORT: $1"; cd /; mount | grep -q " $M " && umount $M; exit 1; }
mnt() { mount.ntfs -o $1 $DEV $M; mount | grep "^$DEV " | grep -q "($2,"; }
case "$1" in install) SRC=$2; FROM="$OLD $V1"; TO=$NEW;; rollback) SRC=$B; FROM="$V1 $NEW"; TO=$OLD;; *) echo "usage: install <file> | rollback"; exit 2;; esac
grep -q " /external_sd " /proc/mounts || die "SD card is not mounted"
mount | grep -q "^$DEV " && die "sda36 is already mounted"
[ "$(h "$SRC")" = $TO ] || die "source file hash"
mkdir -p $M $BK || die mkdir
mnt ro ro || die "ro mount"
CUR=$(h $M/$F); [ "$CUR" = $TO ] && { umount $M; echo "already in place, nothing written"; exit 0; }
case " $FROM " in *" $CUR "*) ;; *) false;; esac || die "unexpected current file $CUR"
cp $M/$F /tmp/sns.cur; [ "$(h /tmp/sns.cur)" = $CUR ] || die "copy of the current file"
[ -e $B ] || { [ $CUR = $OLD ] && cp $M/$F $B; sync; }; [ "$(h $B)" = $OLD ] || die "backup bad"; echo BACKUP_OK
umount $M || die umount
mnt rw,noatime,norecover rw || die "volume not clean or rw mount failed, nothing written"
cat "$SRC" > $M/$F; sync
if [ "$(h $M/$F)" = $TO ]; then echo WRITE_OK; else cat /tmp/sns.cur > $M/$F; sync; [ "$(h $M/$F)" = $CUR ] && die "write bad, previous file restored"; die "WRITE BAD AND RESTORE BAD"; fi
umount $M || die umount
sync; echo 3 > /proc/sys/vm/drop_caches
mnt ro ro || die "ro remount"
R=$(h $M/$F); echo "now $R"; ls -l $M/$F; umount $M || die umount
[ "$R" = $TO ] && echo "UNMOUNTED DONE" || { echo "ABORT: hash after remount is wrong, do not boot Windows"; exit 1; }
