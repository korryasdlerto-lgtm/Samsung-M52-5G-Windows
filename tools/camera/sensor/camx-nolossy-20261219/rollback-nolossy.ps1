# back to the original CamX DLL (run as SYSTEM), then reboot
$d = "C:\Windows\System32\DriverStore\FileRepository\qccamavs7280.inf_arm64_f308deb90e8ab2f0"
$o = "$d\QcDeviceMFT7280.dll"
Rename-Item $o "QcDeviceMFT7280.dll.nolossy" -Force
Rename-Item "$o.orig" "QcDeviceMFT7280.dll"
(Get-FileHash $o -Algorithm MD5).Hash | Out-File C:\m52phone\cam\rollback-nolossy.log
