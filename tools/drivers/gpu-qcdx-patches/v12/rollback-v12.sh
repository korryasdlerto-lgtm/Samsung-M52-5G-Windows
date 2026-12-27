# M52, run in TWRP: sh rollback-v12.sh     Puts display driver v9 back (the .v9 file that gpu12.ps1 left next to it).
# Writes ONLY qcdxkm7280.sys. No ntfsfix/fsck; a volume that is not clean is not written.
DEV=/dev/block/sda36; M=/tmp/m52gpu
F=Windows/System32/DriverStore/FileRepository/qcdx7280.inf_arm64_20f8921c0008c0c3/qcdxkm7280.sys
V9=683afffed0c11362eae85eb1b75c3dc9569a76ae3efa7ff738d0c959a2eb2669
V12=caf1d1798f2f4851507d4d59b6e638997e15aa53d4b8a888ce84ee9093439499
h() { sha256sum "$1" | cut -d' ' -f1; }
die() { echo "ABORT: $1"; cd /; mount | grep -q " $M " && umount $M; exit 1; }
mnt() { mount.ntfs -o $1 $DEV $M; mount | grep "^$DEV " | grep -q "($2,"; }
mount | grep -q "^$DEV " && die "sda36 is already mounted"
mkdir -p $M || die mkdir
mnt ro ro || die "ro mount"
CUR=$(h $M/$F); [ "$CUR" = $V9 ] && { umount $M; echo "v9 is already in place, nothing written"; exit 0; }
[ "$CUR" = $V12 ] || die "unexpected current file $CUR"
cp $M/$F.v9 /tmp/gpu.v9 && cp $M/$F /tmp/gpu.cur || die copy
[ "$(h /tmp/gpu.v9)" = $V9 ] || die "the .v9 file is wrong"
umount $M || die umount
mnt rw,noatime,norecover rw || die "volume not clean or rw mount failed, nothing written"
cat /tmp/gpu.v9 > $M/$F; sync
if [ "$(h $M/$F)" = $V9 ]; then echo WRITE_OK; else cat /tmp/gpu.cur > $M/$F; sync; die "write bad, v12 put back: $(h $M/$F)"; fi
umount $M || die umount
sync; echo 3 > /proc/sys/vm/drop_caches
mnt ro ro || die "ro remount"
R=$(h $M/$F); umount $M || die umount
[ "$R" = $V9 ] && echo "UNMOUNTED DONE" || { echo "ABORT: hash after remount is wrong, do not boot Windows"; exit 1; }
