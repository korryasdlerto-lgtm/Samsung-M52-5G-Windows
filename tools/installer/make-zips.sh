#!/bin/sh
# M52 Windows port: pack the three TWRP zips. usage (in the work folder): sh make-zips.sh <dir with esp-00, win-NN, list> <uefi.img> <stock dtbo.img> <out dir>
set -e
I=$(cd "$(dirname "$0")" && pwd); D=$(readlink -f "$1"); U=$(readlink -f "$2"); DT=$(readlink -f "$3"); mkdir -p "$4"; O=$(readlink -f "$4")
pack() {   # $1 mode, $2 zip name
  S=$O/stage-$1; mkdir -p $S/META-INF/com/google/android; cp $I/update-binary $S/META-INF/com/google/android/; echo 'dummy' > $S/META-INF/com/google/android/updater-script
  echo $1 > $S/mode; cp $I/m52gpt $S/
  if [ $1 = install ]; then cp $U $S/boot.img; cp $DT $S/dtbo.img; cp $D/list $S/list; mkdir -p $S/data; for f in $(cut -d' ' -f1 $D/list); do ln -f $D/$f $S/data/$f; done; fi
  [ -e $O/$2 ] && { echo "$O/$2 exists"; exit 1; }
  (cd $S && zip -9 -q -r $O/$2 META-INF mode m52gpt $( [ $1 = install ] && echo boot.img dtbo.img list data ))
  unzip -tq $O/$2; (cd $O && md5sum $2 | tee $2.md5); ls -l $O/$2
}
pack partition windows11-m52xq-1-partition.zip
pack remove windows11-m52xq-remove.zip
pack install windows11-m52xq-2-windows.zip
