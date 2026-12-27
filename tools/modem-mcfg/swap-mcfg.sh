# M52, run in TWRP: sh swap-mcfg.sh install | rollback      (next to manifest.txt and new/)
# Replaces the modem configuration files of the A52s MCFG package with those of the M52 (manifest: oldsha newsha path).
# No registry edits, no ntfsfix/fsck; an unclean volume is not written. Every old file is saved to the SD card first.
DEV=${DEV:-/dev/block/sda36}; M=${M:-/tmp/m52mcfg}; S=$(cd "$(dirname "$0")" && pwd); BK=${BK:-/external_sd/Win11/backups/mcfg-20261210}
P=$M/Windows/System32/DriverStore/FileRepository/a52s_mcfg_subsys_ext.inf_arm64_ad106b301e2adb96; L=$S/manifest.txt
h() { sha256sum "$1" | cut -d' ' -f1; }
um() { umount $M; }
mnt() { mount.ntfs -o $1 $DEV $M; mount | grep "^$DEV " | grep -q "($2,"; }
[ -n "$M52_TEST" ] && . "$M52_TEST"
die() { echo "ABORT: $1"; cd /; mount | grep -q " $M " && um; exit 1; }
# all <column> <dir>: every file of the manifest in <dir> has the hash from column 1 (old) or 2 (new)
all() { while read o n f; do [ $1 = 1 ] && w=$o || w=$n; [ "$(h "$2/$f")" = $w ] || { echo "hash differs: $f"; return 1; }; done < "$L"; }
put() { while read o n f; do cat "$1/$f" > "$P/$f" || return 1; done < "$L"; sync; }
case "$1" in install) SRC=$S/new; OLDD=$BK; FROM=1; TO=2;; rollback) SRC=$BK; OLDD=$S/new; FROM=2; TO=1;; *) echo "usage: install | rollback"; exit 2;; esac
[ -n "$M52_TEST" ] || grep -q " /external_sd " /proc/mounts || die "SD card is not mounted"
mount | grep -q "^$DEV " && die "sda36 is already mounted"
[ -s "$L" ] || die "no manifest"; all $TO "$SRC" || die "source files"
mkdir -p $M $BK/MCFG || die mkdir
mnt ro ro || die "ro mount"
all $FROM $P || die "unexpected current files, nothing written"
if [ $1 = install ]; then while read o n f; do [ -e "$BK/$f" ] || cp "$P/$f" "$BK/$f"; done < "$L"; sync; all 1 $BK || die "backup bad"; echo BACKUP_OK; fi
um || die umount
mnt rw,noatime,norecover rw || die "volume not clean or rw mount failed, nothing written"
if put "$SRC" && all $TO $P; then echo WRITE_OK; else put "$OLDD"; all $FROM $P && die "write bad, previous files restored"; die "WRITE BAD AND RESTORE BAD"; fi
um || die umount
sync; echo 3 > /proc/sys/vm/drop_caches 2>/dev/null
mnt ro ro || die "ro remount"
all $TO $P && echo "VERIFIED $(wc -l < "$L") files"; um && echo "UNMOUNTED DONE"
