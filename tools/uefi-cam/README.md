# UEFI v9–v11: узлы камер в DSDT (14.12.2026)

**Для чего.** Windows создаёт устройства по таблице DSDT. В таблице A52s платформа камеры зависит от узлов, которых на M52 нет, а микросхемы питания камер S2MPB03 нет совсем.

| Скрипт | Версия | Что делает | Итог |
|---|---|---|---|
| `make-dsdt-cam.py`, `build-cam-uefi.sh` | v9 | в `_DEP` платформы камеры `PML0` → `PEP0`, `NSP0` → `PMIC` | платформа камеры видна |
| `make-dsdt-camp.py`, `build-camp-uefi.sh` | v10 | запись камеры в PEP | **не использовать: загрузка зависала** |
| `make-dsdt-s2mp.py`, `build-s2mp-uefi.sh` | v11 | шина I2C1 и устройство `M52S2B03` (адрес 0x56, GPIO 15) | питание камер работает |

```bash
python3 make-dsdt-cam.py вход-v8.aml DSDT-v9.aml
python3 make-dsdt-s2mp.py DSDT-v9.aml DSDT-v11.aml
M52_PORT=/рабочая/папка bash build-s2mp-uefi.sh
```

Проверка: в Windows есть `ACPI\M52S2B03` и `ACPI\QCOM0A32`. Общий порядок: [docs/УЗЛЫ-И-ДРАЙВЕРЫ.md](../../docs/УЗЛЫ-И-ДРАЙВЕРЫ.md), раздел 4.
