#!/bin/bash
# Пишет BCD с testsigning на ESP (sda35, FAT32). Только после явного "да". Телефон в TWRP. Без reboot.
set -eu
D="$(cd "$(dirname "$0")" && pwd)"
BCDF="${1:-$D/BCD.testsigning-bootlog}"   # файл BCD с testsigning (в репозитории не хранится)
OLD=5266252f883c2a2e8f1a53aa19a43c0be0e36c2414abb92311fe13c47e0aec65   # оригинальный BCD из zip
NEW=806d0e5890a29ce22fecb7869b81a0ba286a8b528ef4deaf72d533b0768a4c11   # BCD.testsigning-bootlog
[ "$(sha256sum "$BCDF" | cut -d' ' -f1)" = "$NEW" ] || { echo "BCD файл изменён - стоп"; exit 1; }
read -r -p "Записать BCD с testsigning на ESP (sda35)? Введите yes: " a; [ "$a" = yes ] || exit 1
adb push "$BCDF" /tmp/BCD.new
adb shell "
set -eu
[ \"\$(cat /sys/class/block/sda35/size)\" = 1048576 ] || { echo размер sda35 не тот; exit 1; }
! grep -q sda35 /proc/mounts || { echo sda35 уже смонтирован; exit 1; }
[ \"\$(sha256sum /tmp/BCD.new | cut -d' ' -f1)\" = $NEW ] || { echo BCD.new повреждён; exit 1; }
mkdir -p /tmp/m52esp
mount -t vfat -o rw /dev/block/sda35 /tmp/m52esp
B=/tmp/m52esp/EFI/Microsoft/Boot/BCD
CUR=\$(sha256sum \$B | cut -d' ' -f1)
echo текущий BCD: \$CUR
[ \"\$CUR\" = $OLD ] || [ \"\$CUR\" = $NEW ] || { echo 'BCD на ESP неизвестный - стоп, ничего не записано'; umount /tmp/m52esp; exit 1; }
cp \$B /external_sd/Win11/BCD.reinstall-original-20261202
[ \"\$(sha256sum /external_sd/Win11/BCD.reinstall-original-20261202 | cut -d' ' -f1)\" = \"\$CUR\" ] || { echo копия не сошлась; umount /tmp/m52esp; exit 1; }
cp /tmp/BCD.new \$B
sync
umount /tmp/m52esp
mount -t vfat -o ro /dev/block/sda35 /tmp/m52esp
sha256sum /tmp/m52esp/EFI/Microsoft/Boot/BCD
umount /tmp/m52esp
grep -c sda35 /proc/mounts || true
"
echo "Готово. Ожидаемый SHA BCD: $NEW. Перезагрузку выполняет пользователь."
