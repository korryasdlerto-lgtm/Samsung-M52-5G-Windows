# M52, run in TWRP:  sh swap-remotefs-normal.sh backup | install | rollback
#   backup   : READ ONLY. Copies modemst1, modemst2, fsc, fsg, efs to the SD card and prints hashes.
#   install  : replaces ONLY qcremotefs7280.sys on the Windows partition (fbb2a7c2 -> c690626e), keeps the old file.
#   rollback : puts fbb2a7c2 back.
# No ntfsfix/fsck; an unclean Windows volume is not written. Modem partitions are never written by this script.
# BASE: /external_sd (default) or /tmp when there is no SD card (then pull the backups to the PC at once).
BASE=${BASE:-/external_sd}
DEV=/dev/block/sda36; M=/tmp/m52rfs; BK=$BASE/Win11/backups/remotefs-normal-20261220; B=$BK/qcremotefs7280.sys.fbb2a7c2
NEWF=$BASE/Win11/remotefs-normal-20261220/signed/qcremotefs7280.sys
F=Windows/System32/DriverStore/FileRepository/qcremotefs7280.inf_arm64_3265c51a2d287a6e/qcremotefs7280.sys
OLD=fbb2a7c2d3e96d3bc6451c7ba7760e1358eccfaaeb0b226b3ec7cbe6527e3f1c; NEW=c690626ec12837b3c38bb0c2d83c4b884227eb3ab48922f2b7f0c63035ec8d8f
h() { sha256sum "$1" | cut -d' ' -f1; }
die() { echo "ABORT: $1"; cd /; mount | grep -q " $M " && umount $M; exit 1; }
mnt() { mount.ntfs -o $1 $DEV $M; mount | grep "^$DEV " | grep -q "($2,"; }
[ $BASE = /tmp ] || grep -q " $BASE " /proc/mounts || die "SD card is not mounted"
mkdir -p $BK || die mkdir
if [ "$1" = backup ]; then
  D=$BK/modem-$(date +%Y%m%d-%H%M%S); mkdir -p $D || die mkdir
  for p in modemst1 modemst2 fsc fsg efs; do
    L=/dev/block/by-name/$p; [ -e $L ] || die "no $L"
    dd if=$L of=$D/$p.img bs=4096 2>/dev/null || die "dd $p"
    a=$(h $L); b=$(h $D/$p.img); [ "$a" = "$b" ] || die "$p copy differs"
    echo "$b  $p.img" >> $D/SHA256SUMS; echo "$p $(stat -c %s $D/$p.img) OK"
  done
  sync; echo "BACKUP DONE $D"; exit 0
fi
case "$1" in install) SRC=$NEWF; FROM=$OLD; TO=$NEW;; rollback) SRC=$B; FROM=$NEW; TO=$OLD;; *) echo "usage: backup | install | rollback"; exit 2;; esac
if [ $1 = install ]; then ls -d $BK/modem-* >/dev/null 2>&1 || die "run backup first"; fi
mount | grep -q "^$DEV " && die "sda36 is already mounted"
[ "$(h $SRC)" = $TO ] || die "source file hash"
mkdir -p $M || die mkdir
mnt ro ro || die "ro mount"
[ "$(h $M/$F)" = $FROM ] || die "unexpected current driver $(h $M/$F)"
if [ $1 = install ]; then [ -e $B ] || cp $M/$F $B; sync; [ "$(h $B)" = $OLD ] || die "backup bad"; echo DRIVER_BACKUP_OK; else cp $M/$F /tmp/rfs.cur; fi
umount $M || die umount
mnt rw,noatime,norecover rw || die "volume not clean or rw mount failed, nothing written"
cat $SRC > $M/$F; sync
if [ "$(h $M/$F)" = $TO ]; then echo WRITE_OK; else [ $1 = install ] && cat $B > $M/$F || cat /tmp/rfs.cur > $M/$F; sync; [ "$(h $M/$F)" = $FROM ] && die "write bad, previous file restored"; die "WRITE BAD AND RESTORE BAD"; fi
umount $M || die umount
sync; echo 3 > /proc/sys/vm/drop_caches
mnt ro ro || die "ro remount"
echo "now $(h $M/$F)"; umount $M && echo "UNMOUNTED DONE"
