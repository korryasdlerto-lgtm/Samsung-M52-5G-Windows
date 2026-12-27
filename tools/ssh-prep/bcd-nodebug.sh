#!/bin/bash
# Пишет BCD с testsigning на ESP (sda35, FAT32). Только после явного "да". Телефон в TWRP. Без reboot.
set -eu
D="$(cd "$(dirname "$0")" && pwd)"
BCDF="${1:-$D/BCD.nodebug}"   # файл BCD с testsigning (в репозитории не хранится)
OLD=5000f804c4ff53cace76d1ece375d4a9142e1c3cae941d9932ced58b22599b46   # BCD с отладкой (слитый)
NEW=294f72e866e1ebb7d4ddab7fe400192f1b53c865ceeea6bd6fc1bfee4a374f5c   # BCD.nodebug (testsigning, без отладки)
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
cp \$B /external_sd/Win11/BCD.with-debug-before-nodebug-20261203
[ \"\$(sha256sum /external_sd/Win11/BCD.with-debug-before-nodebug-20261203 | cut -d' ' -f1)\" = \"\$CUR\" ] || { echo копия не сошлась; umount /tmp/m52esp; exit 1; }
cp /tmp/BCD.new \$B
sync
umount /tmp/m52esp
mount -t vfat -o ro /dev/block/sda35 /tmp/m52esp
sha256sum /tmp/m52esp/EFI/Microsoft/Boot/BCD
umount /tmp/m52esp
grep -c sda35 /proc/mounts || true
"
echo "Готово. Ожидаемый SHA BCD: $NEW. Перезагрузку выполняет пользователь."
