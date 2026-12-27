# tools/touch-install — установка драйвера тача и BCD в Windows из TWRP

Скрипты запускаются на Linux-ПК, телефон Galaxy M52 (m52xq) в **TWRP**, подключён по `adb`. Все скрипты:
останавливаются, если размер раздела или хэш файла не тот; перед записью сохраняют копию на microSD
(`/external_sd/Win11/…`); проверяют результат обратным чтением; ничего не перезагружают; пишут только после ввода `yes`.
Запускать только после явного согласия владельца телефона: это записи в разделы Windows (sda36) и ESP (sda35).

| Файл | Что делает |
|---|---|
| `bcd-fix.sh [файл BCD]` | Записывает BCD с testsigning на ESP (sda35, FAT32, `EFI/Microsoft/Boot/BCD`). Нужен после каждой установки zip Windows: zip возвращает оригинальный BCD без testsigning, и Windows показывает Recovery `0xc0000428` (`qcppx7280.sys`). |
| `make-system.py SYSTEM.in SYSTEM.out` | Добавляет в копию SYSTEM службу `m52tcminst` (Start=2, `cmd.exe /c C:\m52tcm\install.cmd`). Через python3-hivex, больше ничего не меняет. |
| `apply.sh` | Монтирует sda36, сверяет хэш текущего SYSTEM, копирует его на SD, кладёт `C:\m52tcm\*` и подготовленный SYSTEM, проверяет хэши. Хэши `OLD`/`NEW` в начале файла относятся к конкретному SYSTEM: после новой установки образа снимите свежий SYSTEM (`mount.ntfs -o ro`), выполните `make-system.py`, подставьте оба хэша. |
| `install.cmd` | Выполняется один раз при загрузке Windows службой. Выставляет дату 2026-12-03 (часы Windows на телефоне после каждой загрузки = 01.04.2024, а тестовый сертификат создан позже -> `pnputil` падает с `0x800B0101`), добавляет `m52tcm-test.cer` в Root и TrustedPublisher, ставит драйвер `pnputil /add-driver … /install`, пишет всё в `C:\m52tcm\install.log`, при успехе создаёт `done.flag`. CRLF обязателен. |
| `fix2.sh` | Заменяет только `C:\m52tcm\install.cmd`; при отказе монтирования пробует `remove_hiberfile`, затем `force`. |

## «Грязный» раздел NTFS
После жёсткого выключения Windows (или быстрого запуска) `mount.ntfs -o rw` в TWRP отвечает `The disk contains an unclean file system (0, 0). Metadata kept in Windows cache, refused to mount` и тихо монтирует только на чтение. `remove_hiberfile` и `force` не помогают. Помогает `fsck.ntfs -d /dev/block/sda36` (это `ntfsfix`: очищает журнал `$LogFile`, исправляет флаги, данные не трогает). Сначала проверка без записи: `fsck.ntfs -n /dev/block/sda36`.
Свежая установка образа даёт чистый том, поэтому лучший порядок: установить zip Windows -> `bcd-fix.sh` -> драйвер -> только потом первая загрузка.

## Файлы, которых нет в репозитории
`m52tcm.sys`, `.cat`, `m52tcm-test.cer`, BCD и образы UEFI не хранятся (двоичные, подписаны личным тестовым сертификатом). Сборка: `tools/drivers/m52-synaptics-tcm/build-manual.ps1`; подробности в `docs/ИНСТРУКЦИЯ.md`, раздел 19.

## Позднейшие варианты install.cmd (сессия на Windows-ПК, 02.12.2026)
`install-v3.cmd` и `install-v4.cmd`: `pnputil /add-driver` на телефоне после жёстких сбросов падал с `0x570`, поэтому файлы драйвера подменяются из TWRP прямо в `DriverStore\FileRepository\m52tcm.inf_arm64_af8e666866b9edf2`
(нужен `ntfs-3g` из Alpine и `ntfsfix -d`), а `install-v4.cmd` через `reg add` увеличивает файл подкачки (`PagingFiles`) и прописывает `LowerFilters=vhf` для устройства. См. `docs/ИНСТРУКЦИЯ.md`, раздел 20.
