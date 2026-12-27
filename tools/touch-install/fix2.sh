#!/bin/bash
# Заменяет C:\m52tcm\install.cmd на v2 (дата, сертификаты, полный лог). Запись в sda36; телефон в TWRP. Без reboot.
set -eu
D="$(cd "$(dirname "$0")" && pwd)"
NEWC=8be3a1c982c4efbbd47cea74e76ea6520a1019dc11eef399f2849589d8d3448e
OLDC=316056b8455ec72914dcb409894e798a3d494eb76ad7bb616dcf524fcc99cf52
[ "$(sha256sum "$D/install.cmd" | cut -d' ' -f1)" = "$NEWC" ] || { echo "install.cmd изменён - стоп"; exit 1; }
read -r -p "Заменить install.cmd в Windows (sda36, возможно force-монтирование)? Введите yes: " a; [ "$a" = yes ] || exit 1
adb push "$D/install.cmd" /tmp/install.cmd
adb shell "
set -eu
[ \"\$(cat /sys/class/block/sda36/size)\" = 170508248 ] || { echo размер sda36 не тот; exit 1; }
! grep -q sda36 /proc/mounts || { echo sda36 уже смонтирован; exit 1; }
[ \"\$(sha256sum /tmp/install.cmd | cut -d' ' -f1)\" = $NEWC ] || { echo файл повреждён; exit 1; }
mkdir -p /tmp/m52w
isrw() { grep -q '/tmp/m52w .* rw,' /proc/mounts; }
mount.ntfs -o rw /dev/block/sda36 /tmp/m52w || true
if ! isrw; then umount /tmp/m52w 2>/dev/null || true; echo 'пробую remove_hiberfile'; mount.ntfs -o rw,remove_hiberfile /dev/block/sda36 /tmp/m52w || true; fi
if ! isrw; then umount /tmp/m52w 2>/dev/null || true; echo 'пробую force (по явному да пользователя)'; mount.ntfs -o rw,force /dev/block/sda36 /tmp/m52w || true; fi
isrw || { echo 'rw не получилось - стоп, ничего не записано'; umount /tmp/m52w 2>/dev/null || true; exit 1; }
F=/tmp/m52w/m52tcm/install.cmd
[ -f \$F ] || { echo install.cmd не найден - стоп; umount /tmp/m52w; exit 1; }
cp \$F /external_sd/Win11/install.cmd.v1-20261202
cp /tmp/install.cmd \$F
sync
umount /tmp/m52w
mount.ntfs -o ro /dev/block/sda36 /tmp/m52w
sha256sum /tmp/m52w/m52tcm/*
umount /tmp/m52w
grep -c sda36 /proc/mounts || true
"
echo "Готово. install.cmd v2 sha: $NEWC. Перезагрузку выполняет пользователь."
