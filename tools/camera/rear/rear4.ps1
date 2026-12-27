# SYSTEM one-shot task. Autofocus of the main rear camera S5KGW3: driver 1.0.3.0 (lens motor FP5529 on CCI1 master 1) and sensor module v2
# with the actuator section. Log: C:\m52phone\cam\rear4.log
#   -Mode install : hashes, copies 2 new files next to the old ones, pnputil adds rear-drv-v4, keeps BinaryPath, sets ScfgBinaryPath to *_AF, restarts CAMS
#   -Mode rollback: ScfgBinaryPath back to SCFG_REAR_M52_S5KGW3.bin, removes only 1.0.3.0 (Windows returns to 1.0.2.0). The new files stay
# An error during install puts the old ScfgBinaryPath back
param([ValidateSet('install','rollback')][string]$Mode='install')
$ErrorActionPreference='Stop'
$log='C:\m52phone\cam\rear4.log'; function L($t){ "$(Get-Date -f HH:mm:ss) $t" | Out-File $log -Append }
$id='ACPI\QCOM0A26\15'; $r="HKLM:\SYSTEM\CurrentControlSet\Enum\$id\Device Parameters\Resources"; $d='C:\m52phone\cam\rear-drv-v4'
$files=@{
 'qccamrearsensor7280.sys'='E1D0D3CEC8C225E17E79761EA3B95F77D1D8586940F03E73F950AD95DAF40B8B'
 'qccamrearsensor7280.inf'='517631A5D11F3E1F1698F895588AF603C1DEA9871362F9816A5D50C46947613D'
 'qccamrearsensor7280.cat'='E2583FE6DF8495961CB66698F1510AD2FCF4A8169A48A9DF29840D69028C836A'
 'com.qti.sensormodule.m52_s5kgw3v2.bin'='789C0D22807E71201BAEA44B28C8D7358F0C010F1046C6B0B3D9A4B87520C393'
 'SCFG_REAR_M52_S5KGW3_AF.bin'='FBEC369189EF64D3DBFFEE38FCB84B33D425C71325EBE730EF1F03274855F65A'
}
$m='C:\m52phone\cam\m52'; $old="$m\SCFG_REAR_M52_S5KGW3.bin"; $af="$m\SCFG_REAR_M52_S5KGW3_AF.bin"
function State($w){ $p=Get-PnpDevice -InstanceId $id; $v=(Get-PnpDeviceProperty -InstanceId $id -KeyName DEVPKEY_Device_DriverVersion).Data; $x=Get-ItemProperty $r; L "$w CAMS=$($p.Status) $($p.Problem) ver=$v res=$($x.BinaryPath) scfg=$($x.ScfgBinaryPath)" }
L "start $Mode $(whoami)"
try {
  State 'before'
  $o=Get-ItemProperty $r; $res=$o.BinaryPath; $scfg=$o.ScfgBinaryPath
  if(-not $res -or -not $scfg -or -not (Test-Path $res) -or -not (Test-Path $scfg)){ throw 'current paths' }
  if($res -ne "$m\CAMS_RES_M52_S5KGW3.bin" -or $scfg -notin $old,$af){ throw 'the rear slot is not S5KGW3' }
  if($Mode -eq 'install'){
    foreach($k in $files.Keys){ if((Get-FileHash "$d\$k").Hash -ne $files[$k]){throw "hash $k"} }
    foreach($n in 'com.qti.sensormodule.m52_s5kgw3v2.bin','SCFG_REAR_M52_S5KGW3_AF.bin'){
      if(Test-Path "$m\$n"){ if((Get-FileHash "$m\$n").Hash -ne $files[$n]){ throw "$m\$n differs" } } else { Copy-Item "$d\$n" $m; if((Get-FileHash "$m\$n").Hash -ne $files[$n]){ throw "copy $n" } } }
    try { $q=pnputil /add-driver "$d\qccamrearsensor7280.inf" /install; $rc=$LASTEXITCODE; L "pnputil rc $rc"; $q | ? {$_} | % { L "  $_" }; if($rc -notin 0,259,3010){ throw 'pnputil' }; $scfg=$af }
    finally { Set-ItemProperty $r BinaryPath $res; Set-ItemProperty $r ScfgBinaryPath $scfg }
  } else {
    $scfg=$old
    try { foreach($x in Get-WindowsDriver -Online | ? {$_.OriginalFileName -like '*\qccamrearsensor7280.inf' -and $_.Version -eq '1.0.3.0'}){ pnputil /delete-driver $x.Driver /uninstall | Out-Null; L "removed $($x.Driver) rc $LASTEXITCODE" }; pnputil /scan-devices | Out-Null; Start-Sleep 3 }
    finally { Set-ItemProperty $r BinaryPath $res; Set-ItemProperty $r ScfgBinaryPath $scfg }
  }
  State 'paths'
  pnputil /restart-device $id | Out-Null; L "restart rc $LASTEXITCODE"; Start-Sleep 4
  State 'after'
} catch { L ("ERR "+$_.Exception.Message) }
L 'end'
