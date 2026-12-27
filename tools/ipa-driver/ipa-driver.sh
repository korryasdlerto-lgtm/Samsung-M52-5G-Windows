# M52, run in TWRP: sh ipa-driver.sh off | on
# off: renames qcipa7280.sys so that Windows cannot load it; on: renames it back. No registry edits, no ntfsfix/fsck.
# A volume with an unclean journal is not mounted rw and nothing is changed.
DEV=/dev/block/sda36; M=/tmp/m52ipa; F=Windows/System32/DriverStore/FileRepository/a52s_ipa.inf_arm64_2c32f486bf5e57ef/qcipa7280.sys
SUM=93c0e67564186b358725a95ed2463a51810e46c83cd207144ca97f5991e813be
h() { sha256sum "$1" | cut -d' ' -f1; }
die() { echo "ABORT: $1"; cd /; mount | grep -q " $M " && umount $M; exit 1; }
case "$1" in off) A=$F; B=$F.off;; on) A=$F.off; B=$F;; *) echo "usage: off | on"; exit 2;; esac
mount | grep -q "^$DEV " && die "sda36 is already mounted"
mkdir -p $M || die mkdir
mount.ntfs -o rw,noatime,norecover $DEV $M; mount | grep "^$DEV " | grep -q "(rw," || die "volume not clean or rw mount failed, nothing changed"
[ -e $M/$B ] && die "target name exists"
[ "$(h $M/$A)" = $SUM ] || die "unexpected driver file"
mv $M/$A $M/$B; sync; [ "$(h $M/$B)" = $SUM ] && [ ! -e $M/$A ] || die "rename failed"
umount $M && echo "IPA_DRIVER_$1 DONE"
