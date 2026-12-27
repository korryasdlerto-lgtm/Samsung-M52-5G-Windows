# M52, run in TWRP: sh swap-qcdx-v9.sh install <v9 file> | rollback
# Replaces ONLY qcdxkm7280.sys in the Windows DriverStore: install v8 -> v9, rollback v9 -> v8.
# No ntfsfix/fsck; an unclean volume is not written.
DEV=/dev/block/sda36; M=/tmp/m52gpu; BK=/external_sd/Win11/backups/gpu-qcdx-v8-20261210; B=$BK/qcdxkm7280.sys.v8
F=Windows/System32/DriverStore/FileRepository/qcdx7280.inf_arm64_20f8921c0008c0c3/qcdxkm7280.sys
OLD=19ca7def4cee556e77848ea222421281327cfbb5231e492777b37bf705cb5576
NEW=683afffed0c11362eae85eb1b75c3dc9569a76ae3efa7ff738d0c959a2eb2669
h() { sha256sum "$1" | cut -d' ' -f1; }
die() { echo "ABORT: $1"; cd /; mount | grep -q " $M " && umount $M; exit 1; }
mnt() { mount.ntfs -o $1 $DEV $M; mount | grep "^$DEV " | grep -q "($2,"; }
case "$1" in install) SRC=$2; FROM=$OLD; TO=$NEW;; rollback) SRC=$B; FROM=$NEW; TO=$OLD;; *) echo "usage: install <file> | rollback"; exit 2;; esac
grep -q " /external_sd " /proc/mounts || die "SD card is not mounted"
mount | grep -q "^$DEV " && die "sda36 is already mounted"
[ "$(h "$SRC")" = $TO ] || die "source file hash"
mkdir -p $M $BK || die mkdir
mnt ro ro || die "ro mount"
CUR=$(h $M/$F); [ "$CUR" = $TO ] && { umount $M; echo "already in place, nothing written"; exit 0; }
[ "$CUR" = $FROM ] || die "unexpected current file $CUR"
cp $M/$F /tmp/gpu.cur; [ "$(h /tmp/gpu.cur)" = $CUR ] || die "copy of the current file"
[ -e $B ] || { [ $CUR = $OLD ] && cp $M/$F $B; sync; }; [ "$(h $B)" = $OLD ] || die "backup bad"; echo BACKUP_OK
umount $M || die umount
mnt rw,noatime,norecover rw || die "volume not clean or rw mount failed, nothing written"
cat "$SRC" > $M/$F; sync
if [ "$(h $M/$F)" = $TO ]; then echo WRITE_OK; else cat /tmp/gpu.cur > $M/$F; sync; [ "$(h $M/$F)" = $CUR ] && die "write bad, previous file restored"; die "WRITE BAD AND RESTORE BAD"; fi
umount $M || die umount
sync; echo 3 > /proc/sys/vm/drop_caches
mnt ro ro || die "ro remount"
R=$(h $M/$F); echo "now $R"; ls -l $M/$F; umount $M || die umount
[ "$R" = $TO ] && echo "UNMOUNTED DONE" || { echo "ABORT: hash after remount is wrong, do not boot Windows"; exit 1; }
