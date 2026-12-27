#!/bin/bash
# verify-v1v5-par.sh: verify-v1v5.sh with the data parts checked three at a time.
export Z=../windows11-arm64-m52xq-install-v1-v5.zip; bad=0
unzip -p "$Z" list | xargs -P3 -L1 bash -c 'h=$(unzip -p "$Z" "data/$0" | md5sum | cut -d" " -f1); [ "$h" = "$4" ] && echo "OK $0" || { echo "BAD $0"; exit 1; }' || bad=1
[ "$(unzip -p "$Z" list | wc -l)" = "$(unzip -Z1 "$Z" | grep -c '^data/')" ] || { echo "BAD part count"; bad=1; }
for x in "boot.img:boot-v14.img" "dtbo.img:dtbo-windows.img" "META-INF/com/google/android/update-binary:update-binary-v2" "banner:banner"; do
  unzip -p "$Z" "${x%%:*}" | cmp - "${x#*:}" >/dev/null && echo "OK ${x#*:}" || { echo "BAD ${x#*:}"; bad=1; }
done
[ "$(unzip -p "$Z" list | awk '$1=="esp-00"{print $5}')" = "$(md5sum < v5-esp.img | cut -d' ' -f1)" ] && echo "OK esp = v5-esp.img" || { echo "BAD esp"; bad=1; }
echo "mode: $(unzip -p "$Z" mode)"; echo "bad=$bad"
