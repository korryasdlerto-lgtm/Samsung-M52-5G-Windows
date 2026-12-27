#!/bin/bash
# verify-v1v5.sh: every data/ member of the zip vs md5 in 'list'; boot/dtbo/update-binary/banner/mode vs the build files.
Z=../windows11-arm64-m52xq-install-v1-v5.zip; bad=0
while read n p o s m; do
  h=$(unzip -p "$Z" "data/$n" | md5sum | cut -d' ' -f1)
  [ "$h" = "$m" ] && echo "OK $n" || { echo "BAD $n $h != $m"; bad=1; }
done < <(unzip -p "$Z" list)
for x in "boot.img:boot-v14.img" "dtbo.img:dtbo-windows.img" "META-INF/com/google/android/update-binary:update-binary-v2" "banner:banner"; do
  a=${x%%:*}; b=${x#*:}; unzip -p "$Z" "$a" | cmp - "$b" >/dev/null && echo "OK $a = $b" || { echo "BAD $a"; bad=1; }
done
echo "mode: $(unzip -p "$Z" mode)"; unzip -p "$Z" banner
zipinfo "$Z" META-INF/com/google/android/update-binary | cut -c1-10
unzip -l "$Z" | tail -1
echo "bad=$bad"
