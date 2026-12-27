# SYSTEM one-shot task. Rear slot driver 1.0.2.0: 30 ms pause after the sensor power-on (S5KGW3 needs it). Log: C:\m52phone\cam\rear3.log
#   -Mode install : hashes, pnputil adds rear-drv-v3. The INF writes the IMX258 paths, so the current paths are saved first and written back, then CAMS is restarted
#   -Mode rollback: removes only 1.0.2.0 (Windows returns to 1.0.1.0), keeps the current paths
param([ValidateSet('install','rollback')][string]$Mode='install')
$ErrorActionPreference='Stop'
$log='C:\m52phone\cam\rear3.log'; function L($t){ "$(Get-Date -f HH:mm:ss) $t" | Out-File $log -Append }
$id='ACPI\QCOM0A26\15'; $r="HKLM:\SYSTEM\CurrentControlSet\Enum\$id\Device Parameters\Resources"; $d='C:\m52phone\cam\rear-drv-v3'
$files=@{
 'qccamrearsensor7280.sys'='B5FB81E462EBA20E5D943BDEC89DD5FCFBAE371B24AC7C8628AEB68812C30F9F'
 'qccamrearsensor7280.inf'='B2D22819E78E387C51A1578DD83B58FDF935B706E150DDD28EB435984551FBAB'
 'qccamrearsensor7280.cat'='B5E87216B9096219B1ABE61DE8AAA74AE907C56989FD9FC3C17945F2B1C7C993'
}
function State($w){ $p=Get-PnpDevice -InstanceId $id; $v=(Get-PnpDeviceProperty -InstanceId $id -KeyName DEVPKEY_Device_DriverVersion).Data; $x=Get-ItemProperty $r; L "$w CAMS=$($p.Status) $($p.Problem) ver=$v res=$($x.BinaryPath) scfg=$($x.ScfgBinaryPath)" }
L "start $Mode $(whoami)"
try {
  State 'before'
  $o=Get-ItemProperty $r; $res=$o.BinaryPath; $scfg=$o.ScfgBinaryPath
  if(-not $res -or -not $scfg -or -not (Test-Path $res) -or -not (Test-Path $scfg)){ throw 'current paths' }
  if($Mode -eq 'install'){
    foreach($k in $files.Keys){ if((Get-FileHash "$d\$k").Hash -ne $files[$k]){throw "hash $k"} }
    try { $q=pnputil /add-driver "$d\qccamrearsensor7280.inf" /install; L "pnputil rc $LASTEXITCODE"; $q | ? {$_} | % { L "  $_" } }
    finally { Set-ItemProperty $r BinaryPath $res; Set-ItemProperty $r ScfgBinaryPath $scfg }
  } else {
    try { foreach($x in Get-WindowsDriver -Online | ? {$_.OriginalFileName -like '*\qccamrearsensor7280.inf' -and $_.Version -eq '1.0.2.0'}){ pnputil /delete-driver $x.Driver /uninstall | Out-Null; L "removed $($x.Driver) rc $LASTEXITCODE" }; pnputil /scan-devices | Out-Null; Start-Sleep 3 }
    finally { Set-ItemProperty $r BinaryPath $res; Set-ItemProperty $r ScfgBinaryPath $scfg }
  }
  State 'paths'
  pnputil /restart-device $id | Out-Null; L "restart rc $LASTEXITCODE"; Start-Sleep 4
  State 'after'
} catch { L ("ERR "+$_.Exception.Message) }
L 'end'
