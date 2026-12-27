#!/bin/bash
# ЗАПИСЬ в раздел Windows телефона (sda36, NTFS). Запускать ТОЛЬКО после явного "да" пользователя.
# Телефон в TWRP, adb виден. Без reboot. Откат: см. README.txt.
set -eu
D="$(cd "$(dirname "$0")" && pwd)"
OLD=d60d9e8e64b0aac74ebf126299220c42721e5c6a4512cbee70743066d6743e2c   # SYSTEM.cur (снят ro 02.12)
NEW=0c602c35bae5e48b6555f4cac34d44b2ecabd119e1e08559598602b054229fd1   # SYSTEM.new
SD=/external_sd/Win11/touch-driver-01dec/build-02dec
[ "$(sha256sum "$D/SYSTEM.new" | cut -d' ' -f1)" = "$NEW" ] || { echo "SYSTEM.new изменён - стоп"; exit 1; }
read -r -p "Записать драйвер тача в Windows на sda36? Введите yes: " a; [ "$a" = yes ] || exit 1
adb push "$D/SYSTEM.new" "$D/install.cmd" /tmp/
adb shell "
set -eu
[ \"\$(cat /sys/class/block/sda36/size)\" = 170508248 ] || { echo размер sda36 не тот; exit 1; }
! grep -q sda36 /proc/mounts || { echo sda36 уже смонтирован; exit 1; }
[ \"\$(sha256sum /tmp/SYSTEM.new | cut -d' ' -f1)\" = $NEW ] || { echo SYSTEM.new повреждён; exit 1; }
for f in m52tcm.sys m52tcm.inf m52tcm.cat m52tcm-test.cer; do grep -q \"\$(sha256sum $SD/\$f | cut -d' ' -f1)\" $SD/SHA256SUMS.txt || { echo хэш \$f не сходится; exit 1; }; done
mkdir -p /tmp/m52w
mount.ntfs -o rw /dev/block/sda36 /tmp/m52w
if ! grep -q '/tmp/m52w .* rw,' /proc/mounts; then
  echo 'rw не получилось (Windows выключена через быстрый запуск); пробую remove_hiberfile (по явному да пользователя)'
  umount /tmp/m52w 2>/dev/null || true
  mount.ntfs -o rw,remove_hiberfile /dev/block/sda36 /tmp/m52w
  grep -q '/tmp/m52w .* rw,' /proc/mounts || { echo 'rw всё равно нет - стоп, ничего не записано'; umount /tmp/m52w 2>/dev/null || true; exit 1; }
fi
C=/tmp/m52w/Windows/System32/config/SYSTEM
[ \"\$(sha256sum \$C | cut -d' ' -f1)\" = $OLD ] || { echo 'SYSTEM на телефоне изменился - стоп'; umount /tmp/m52w; exit 1; }
cp \$C /external_sd/Win11/SYSTEM.before-touchdrv-20261202
[ \"\$(sha256sum /external_sd/Win11/SYSTEM.before-touchdrv-20261202 | cut -d' ' -f1)\" = $OLD ] || { echo копия не сошлась; umount /tmp/m52w; exit 1; }
mkdir -p /tmp/m52w/m52tcm
cp $SD/m52tcm.sys $SD/m52tcm.inf $SD/m52tcm.cat $SD/m52tcm-test.cer /tmp/m52w/m52tcm/
cp /tmp/install.cmd /tmp/m52w/m52tcm/install.cmd
cp /tmp/SYSTEM.new \$C
sync
umount /tmp/m52w
mount.ntfs -o ro /dev/block/sda36 /tmp/m52w
sha256sum /tmp/m52w/Windows/System32/config/SYSTEM /tmp/m52w/m52tcm/*
umount /tmp/m52w
grep -c sda36 /proc/mounts || true
"
echo "Готово. Ожидаемый SHA SYSTEM: $NEW. Перезагрузку выполняет пользователь."
