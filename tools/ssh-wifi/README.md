# SSH по Wi-Fi в Windows на Galaxy M52

**Как включить у себя, по шагам: [docs/ОТЛАДКА-SSH.md](../../docs/ОТЛАДКА-SSH.md).** Ниже — что делает каждый файл.

Win32-OpenSSH ARM64 10.4.0.0p1 (`OpenSSH-ARM64.zip`, SHA-256 `d2b1928225479fec9e0c938f527fdb5ed676446cca1bbcc5af84aca1f272842e`,
github.com/PowerShell/Win32-OpenSSH, в репо не кладётся).

| Файл | Назначение |
|---|---|
| `install-ssh.cmd` (v3) | ставит sshd **без PowerShell** (в первых образах не было .NET Framework 4, и `powershell.exe` не запускался): `tar -xf` → `C:\Program Files\OpenSSH`, права через `icacls` по SID (группа администраторов в русской Windows называется «Администраторы»), `sc create sshd` + `sc privs` (как `install-sshd.ps1`), `MitigationOptions`, `sshd_config_default`, ключ в `administrators_authorized_keys` и в `.ssh\authorized_keys` профилей, правило брандмауэра `M52-OpenSSH-22` (TCP 22, все профили). Флаг `C:\m52tcm\ssh-done.flag` только если sshd RUNNING. Лог `C:\m52tcm\ssh-install.log` |
| `1-install-ssh.cmd`, `2-remove-ssh.cmd` | запуск и удаление двойным нажатием на телефоне |
| `install-ssh-v2-powershell.cmd.txt` | первая версия через `install-sshd.ps1` — не работает в этом образе (для истории) |
| `iplog.cmd` | каждую загрузку через ~2 мин пишет `ipconfig`, состояние sshd, порт 22 и пользователей в `C:\m52tcm\ip.txt` (читать из TWRP) |
| `apply-ssh.sh` | запись из TWRP: копия `install.cmd` на карту, запись `install.cmd` + `ssh\*` в `C:\m52tcm`, проверка SHA-256. Ожидает рядом `install.cmd`, `SHA256SUMS`, папку `ssh/` (zip, `install-ssh.cmd`, `iplog.cmd`, `authorized_keys`). Серийник adb — `ADB_SERIAL` |

Запуск: `install.cmd` (v20+, `tools/touch-install/install-v21.cmd`) стартует `iplog.cmd` и, пока нет флага, `install-ssh.cmd` отдельными процессами.

Вход: `ssh -i ~/.ssh/<ключ> <пользователь>@<IP>`. Передача файлов: только `scp -O` (старый протокол), обычный scp/sftp обрывается.

Особенности:
- **IP меняется при каждой загрузке**: MAC Wi-Fi каждый раз новый (OUI `00:03:7f`, Qualcomm). Найти телефон: перебор порта 22 в своей подсети.
- SSH-сеанс получает **временный профиль** (`C:\Users\TEMP.<ПК>.NNN`), а не профиль пользователя. Поэтому `HKCU` по SSH — это не тот HKCU, что у рабочего стола. Пользовательские настройки писать через `reg load` в `NTUSER.DAT` при загрузке (см. `install-v21.cmd`).
- Счётчики `typeperf` в русской Windows русские; список счётчиков передавать файлом в UTF-16 (`typeperf -cf`).
