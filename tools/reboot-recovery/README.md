# Перезагрузка в Recovery из Windows (Galaxy M52)

Нужен UEFI с драйвером `tools/drivers/m52-reboot-mode` (v4).

| Файл | Назначение |
|---|---|
| `m52-twrp.cmd` | ставит флаг `\EFI\m52\twrp.flg` на ESP и перезагружает. Без прав администратора сам перезапускается с запросом UAC (VBScript `ShellExecute … "runas"`, PowerShell в образе не работает). Лог `C:\m52tcm\twrp\twrp.log` |
| `mklnk.vbs.utf8.txt` | создаёт ярлыки «Перезагрузка в Recovery» в `C:\Users\Public\Desktop` и в общем меню «Пуск» (удаляет старые «Перезагрузка в TWRP» / «Перезагрузка в рекавери»). **Перед запуском перекодировать в UTF-16 LE с BOM** (иначе cscript испортит русские имена): `iconv -f utf-8 -t utf-16le mklnk.vbs.utf8.txt \| (printf '\xff\xfe'; cat) > mklnk.vbs`, затем в Windows `cscript //nologo mklnk.vbs` (от администратора) |
| `m52fw/` | диагностика v1/v2: `m52fw.exe` без CRT читает `OsIndicationsSupported`/`OsIndications`, с аргументом `twrp` ставит `OsIndications |= 1` и перезагружает. Для v4 не нужен. Сборка на Linux (clang/lld 14): `llvm-dlltool -m arm64 -d kernel32.def -l kernel32.lib` (то же для advapi32), `clang --target=aarch64-pc-windows-msvc -O2 -ffreestanding -fno-stack-protector -fshort-wchar -c m52fw.c`, `lld-link /subsystem:console /entry:mainCRTStartup /nodefaultlib /machine:arm64 m52fw.obj kernel32.lib advapi32.lib` |
| `bcd-restore-debug.sh` | откат `bcdedit /debug off` из TWRP: берёт `C:\m52tcm\twrp\BCD-debug-on-backup` (раздел Windows только на чтение), сохраняет текущий BCD на карту, пишет BCD с отладкой на ESP. Серийник adb — переменная `ADB_SERIAL` |

Установка в Windows (по SSH или вручную): положить `m52-twrp.cmd` в `C:\m52tcm\twrp\`, выполнить `mklnk.vbs` от администратора.
