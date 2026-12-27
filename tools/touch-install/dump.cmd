@echo off
set D=C:\m52tcm
echo ==== dump %date% %time% > %D%\dump.log
pnputil /enum-devices /connected > %D%\devices.txt 2>&1
pnputil /enum-devices /problem > %D%\problems.txt 2>&1
pnputil /enum-devices /class Bluetooth > %D%\bt.txt 2>&1
pnputil /enum-devices /class Net > %D%\net.txt 2>&1
pnputil /enum-devices /class Sensor > %D%\sensor.txt 2>&1
powershell -NoProfile -ExecutionPolicy Bypass -Command "Get-PnpDevice -PresentOnly | Select-Object Class,FriendlyName,InstanceId,Status,Problem | Format-Table -AutoSize | Out-String -Width 300" > %D%\pnp.txt 2>&1
powershell -NoProfile -ExecutionPolicy Bypass -Command "Get-NetAdapter -IncludeHidden | Format-List *" > %D%\netadapter.txt 2>&1
sc query bthserv > %D%\svc.txt 2>&1
sc query WlanSvc >> %D%\svc.txt 2>&1
echo ==== done %time% >> %D%\dump.log
