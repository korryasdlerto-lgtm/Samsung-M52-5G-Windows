# M52, run in TWRP: sh swap.sh install | rollback-gpu | rollback-modem
# Replaces ONLY qcdxkm7280.sys (v6 <-> v7) and/or qcmpss7280.mbn (A52s <-> M52) on the Windows partition.
# No ntfsfix/fsck. norecover: a volume with an unclean journal is not mounted rw and nothing is written.
DEV=/dev/block/sda36; M=/tmp/m52swap; W=/external_sd/Win11; BK=$W/backups/v7-modem-20261209
R=Windows/System32/DriverStore/FileRepository
G=$R/qcdx7280.inf_arm64_20f8921c0008c0c3/qcdxkm7280.sys; P=$R/a52s_subsys_ext_mpss.inf_arm64_f84ed3e498c035b0/qcmpss7280.mbn
V6=2ad442e3ebd4046e7ba9b0c6ac62871bda2c032a2cbb42ac74bca11e371f7f3a; V7=360054af42c7670900504e50cca70f66a6f065cf826d811ebfb337bf7d617362
MA=7d54663326bb08b1ebadcc60bfb44c01d3ebeb514bde0d704e595acfffa1ab8a; MM=ded85bbcf99d7baa0ca8ae964cd835daa7836cace51e5498ca32a787e780c0a3
h() { sha256sum "$1" | cut -d' ' -f1; }
die() { echo "ABORT: $1"; cd /; mount | grep -q " $M " && umount $M; exit 1; }
case "$1" in install|rollback-gpu|rollback-modem) ;; *) echo "usage: $0 install|rollback-gpu|rollback-modem"; exit 2;; esac
mount | grep -q "^$DEV " && die "sda36 is already mounted"
mkdir -p $M $BK || die mkdir
mnt() { mount.ntfs -o $1 $DEV $M; mount | grep "^$DEV " | grep -q "($2,"; }
# backup of a file, only with the expected hash: bk <path> <hash> <name>
bk() { [ "$(h $M/$1)" = $2 ] || die "unexpected current $3"; [ -e $BK/$3 ] || cp $M/$1 $BK/$3; sync; [ "$(h $BK/$3)" = $2 ] || die "backup bad $3"; echo "BACKUP_OK $3"; }
# put <new> <newhash> <path> <backup name> <oldhash>
put() { cat "$1" > "$M/$3"; sync; if [ "$(h $M/$3)" = $2 ]; then echo "WRITE_OK $3"; else cat "$BK/$4" > "$M/$3"; sync; [ "$(h $M/$3)" = $5 ] && die "write bad, old file restored: $3"; die "WRITE BAD AND RESTORE BAD: $3"; fi; }
N7=$W/gpu-drvpatch-20261209-v7/signed/qcdxkm7280.sys; NM=$W/modem-20261209/qcmpss7280.mbn
if [ "$1" = install ]; then [ "$(h $N7)" = $V7 ] || die "v7 on SD"; [ "$(h $NM)" = $MM ] || die "M52 modem on SD"; fi
mnt ro ro || die "ro mount"
case "$1" in
 install) bk $G $V6 qcdxkm7280.sys.v6; bk $P $MA qcmpss7280.mbn.a52s;;
 rollback-gpu) bk $G $V7 qcdxkm7280.sys.v7; [ "$(h $BK/qcdxkm7280.sys.v6)" = $V6 ] || die "v6 backup";;
 rollback-modem) bk $P $MM qcmpss7280.mbn.m52; [ "$(h $BK/qcmpss7280.mbn.a52s)" = $MA ] || die "a52s backup";;
esac
umount $M || die umount
mnt rw,noatime,norecover rw || die "volume not clean or rw mount failed, nothing written"
case "$1" in
 install) put $N7 $V7 $G qcdxkm7280.sys.v6 $V6; put $NM $MM $P qcmpss7280.mbn.a52s $MA;;
 rollback-gpu) put $BK/qcdxkm7280.sys.v6 $V6 $G qcdxkm7280.sys.v7 $V7;;
 rollback-modem) put $BK/qcmpss7280.mbn.a52s $MA $P qcmpss7280.mbn.m52 $MM;;
esac
umount $M || die umount
sync; echo 3 > /proc/sys/vm/drop_caches
mnt ro ro || die "ro remount"
echo "gpu   $(h $M/$G)"; echo "modem $(h $M/$P)"; umount $M && echo "UNMOUNTED DONE"
