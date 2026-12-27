$d = "C:\Windows\System32\DriverStore\FileRepository\qccamavs7280.inf_arm64_f308deb90e8ab2f0"
$o = "$d\QcDeviceMFT7280.dll"; $log = "C:\m52phone\cam\swap-nolossy.log"
"start $(Get-Date -f HH:mm:ss) user $(whoami)" | Out-File $log
try {
 $h = (Get-FileHash $o -Algorithm MD5).Hash; "before: $h" | Out-File $log -Append
 if ($h -ne "F1D782E4F07E1EE5A0BB2F0D0E2C7D09" -and -not $h.StartsWith("F1D782E4")) { throw "installed DLL is not the original" }
 if (-not (Test-Path "$o.orig")) { Rename-Item $o "QcDeviceMFT7280.dll.orig" -EA Stop }
 Copy-Item C:\m52phone\cam\QcDeviceMFT7280-nolossy.dll $o -Force -EA Stop
 "now: " + (Get-FileHash $o -Algorithm MD5).Hash + " orig: " + (Get-FileHash "$o.orig" -Algorithm MD5).Hash | Out-File $log -Append
} catch { "ERR " + $_.Exception.Message | Out-File $log -Append }
