# M52 Windows, admin PowerShell over ssh. Replaces ONLY C:\Windows\System32\drivers\SM5714Pmic.sys (v2 OTG -> v3 AFC).
# The loaded file cannot be overwritten, so the old one is renamed (kept as SM5714Pmic.sys.v2-otg) and also copied to C:\m52afc.
# Takes effect after "pnputil /restart-device ACPI\SM5714P\1" or a reboot. Does not restart anything itself.
$ErrorActionPreference = 'Stop'
$d = 'C:\Windows\System32\drivers\SM5714Pmic.sys'; $old = "$d.v2-otg"; $new = 'C:\m52afc\SM5714Pmic.sys'
$V2 = '7CCFFEC3E553756BC011506FA6492E76AAD9DCB5C531FAEE4E92CFC759C516DB'; $V3 = '343A49DD965E5C84129680E320B7F1A7172D4EBE56FE1D853267227C84F6B36B'
if ((Get-FileHash $new).Hash -ne $V3) { throw 'new file hash' }
if ((Get-FileHash $d).Hash -ne $V2) { throw 'current driver is not v2' }
if (Test-Path $old) { throw "$old already exists" }
Copy-Item $d C:\m52afc\SM5714Pmic.sys.v2-otg -Force
if ((Get-FileHash C:\m52afc\SM5714Pmic.sys.v2-otg).Hash -ne $V2) { throw 'backup bad' }
Rename-Item $d $old
Copy-Item $new $d
if ((Get-FileHash $d).Hash -ne $V3) { Remove-Item $d; Rename-Item $old $d; throw 'write bad, v2 restored' }
'INSTALL_OK'
