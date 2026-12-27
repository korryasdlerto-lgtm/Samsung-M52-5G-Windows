# Back to v2: the v3 file is moved to C:\m52afc\SM5714Pmic.sys.v3-removed, v2 gets its name back. Then restart the device or reboot.
$ErrorActionPreference = 'Stop'
$d = 'C:\Windows\System32\drivers\SM5714Pmic.sys'; $old = "$d.v2-otg"
$V2 = '7CCFFEC3E553756BC011506FA6492E76AAD9DCB5C531FAEE4E92CFC759C516DB'
if ((Get-FileHash $old).Hash -ne $V2) { throw 'v2 copy missing or bad' }
Move-Item $d C:\m52afc\SM5714Pmic.sys.v3-removed -Force
Rename-Item $old $d
if ((Get-FileHash $d).Hash -ne $V2) { throw 'rollback bad' }
'ROLLBACK_OK'
