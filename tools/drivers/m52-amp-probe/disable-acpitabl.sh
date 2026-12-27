# M52, run in TWRP: sh disable-acpitabl.sh
# Rescue if Windows does not start after adding acpitabl.dat: renames it to acpitabl.dat.off. Nothing else is changed.
# No ntfsfix/fsck; an unclean volume is not written.
DEV=/dev/block/sda36; M=/tmp/m52acpi; F=Windows/System32/acpitabl.dat
WANT=f0f47a585e6247d7744e21c3c00ab529dcaa1f6804c5cd8ce14995e26b58892a
h() { sha256sum "$1" | cut -d' ' -f1; }
die() { echo "ABORT: $1"; cd /; mount | grep -q " $M " && umount $M; exit 1; }
mnt() { mount.ntfs -o $1 $DEV $M; mount | grep "^$DEV " | grep -q "($2,"; }
mount | grep -q "^$DEV " && die "sda36 is already mounted"
mkdir -p $M || die mkdir
mnt ro ro || die "ro mount"
[ -e $M/$F ] || { umount $M; echo "no acpitabl.dat, nothing to do"; exit 0; }
[ "$(h $M/$F)" = $WANT ] || die "this is not our file"
[ -e $M/$F.off ] && die "acpitabl.dat.off already exists"
umount $M || die umount
mnt rw,noatime,norecover rw || die "volume not clean or rw mount failed, nothing written"
mv $M/$F $M/$F.off; sync; umount $M || die umount
mnt ro ro || die "ro remount"
[ ! -e $M/$F ] && [ "$(h $M/$F.off)" = $WANT ]; R=$?; umount $M || die umount
[ $R = 0 ] && echo "UNMOUNTED DONE" || { echo "ABORT: check after the rename failed"; exit 1; }
