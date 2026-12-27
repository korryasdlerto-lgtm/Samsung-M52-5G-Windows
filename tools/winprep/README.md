# Подготовка образа Windows на Linux

**Для чего.** Сделать разделы ESP и Windows без Windows-ПК: Windows PE запускается в QEMU, разворачивает `install.wim` и добавляет драйверы.

| Файл | Для чего |
|---|---|
| `prepare-and-run.sh` | весь процесс, запускается в Docker |
| `startnet.cmd`, `install.cmd` | выполняются внутри Windows PE |
| `cut-partitions.py` | вырезает `esp.img` и `win.img` |
| `boottest.sh`, `shot.py` | проверка загрузки и снимок экрана QEMU |

Команда запуска записана в начале `prepare-and-run.sh`, пояснения — `docs/ИНСТРУКЦИЯ.md`, раздел 15.
