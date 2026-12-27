# UEFI 10.12.2026: microSD и USB OTG

Добавляет в сборку драйвер карты `SdccDxe` (модуль M52 с патчем A52s) и узел SM5714 MUIC в DSDT, чтобы Windows управляла портом USB. До прошивки должен стоять драйвер SM5714 с OTG (`tools/drivers/sm5714-otg` или новее).

```bash
M52_ROOT=/рабочая/папка sh build-sd-otg-uefi.sh
python3 check-image.py старый.img новый.img SdccDxe.efi DSDT.aml     # сравнить модули двух образов
```

Проверка: карта и флешка видны в Проводнике. См. [docs/УЗЛЫ-И-ДРАЙВЕРЫ.md](../../docs/УЗЛЫ-И-ДРАЙВЕРЫ.md), раздел 4, и `docs/ИНСТРУКЦИЯ.md`, раздел 38.
