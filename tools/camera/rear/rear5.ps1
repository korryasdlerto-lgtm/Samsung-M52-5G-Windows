# SYSTEM one-shot task. Autofocus, start of lens travel 320 instead of 386 (infinity of this camera is 335). Only files and ScfgBinaryPath, no driver.
#   -Mode install : hashes, copies 2 new files to C:\m52phone\cam\m52, ScfgBinaryPath -> *_AF320, restarts CAMS
#   -Mode rollback: ScfgBinaryPath -> *_AF (386), restarts CAMS. Files stay. Log: C:\m52phone\cam\rear5.log
param([ValidateSet('install','rollback')][string]$Mode='install')
$ErrorActionPreference='Stop'
$files=@{'com.qti.sensormodule.m52_s5kgw3v3.bin'='90c60332dfc7c411fa43edafcc1de0525b0b91cf200f7705f99495386fb16657'; 'SCFG_REAR_M52_S5KGW3_AF320.bin'='9642128f9bcf87dea137ddf7f9ef05a512c6dfa900a9b0c69666324de84092d2'}
$log='C:\m52phone\cam\rear5.log'; function L($t){ "$(Get-Date -f HH:mm:ss) $t" | Out-File $log -Append }
$id='ACPI\QCOM0A26\15'; $r="HKLM:\SYSTEM\CurrentControlSet\Enum\$id\Device Parameters\Resources"; $d='C:\m52phone\cam\rear-af320'
$m='C:\m52phone\cam\m52'; $af="$m\SCFG_REAR_M52_S5KGW3_AF.bin"; $new="$m\SCFG_REAR_M52_S5KGW3_AF320.bin"
function State($w){ $p=Get-PnpDevice -InstanceId $id; $v=(Get-PnpDeviceProperty -InstanceId $id -KeyName DEVPKEY_Device_DriverVersion).Data; L "$w CAMS=$($p.Status) $($p.Problem) ver=$v scfg=$((Get-ItemProperty $r).ScfgBinaryPath)" }
L "start $Mode"
try {
  State 'before'
  if((Get-ItemProperty $r).ScfgBinaryPath -notin $af,$new){ throw 'unexpected ScfgBinaryPath' }
  if(Get-Process WindowsCamera -EA 0){ throw 'Camera app is open' }
  if($Mode -eq 'install'){
    foreach($n in $files.Keys){
      if((Get-FileHash "$d\$n").Hash -ne $files[$n]){ throw "hash $n" }
      if(-not (Test-Path "$m\$n")){ Copy-Item "$d\$n" $m }
      if((Get-FileHash "$m\$n").Hash -ne $files[$n]){ throw "$m\$n differs" } }
    Set-ItemProperty $r ScfgBinaryPath $new
  } else { Set-ItemProperty $r ScfgBinaryPath $af }
  pnputil /restart-device $id | Out-Null; L "restart rc $LASTEXITCODE"; Start-Sleep 4
  State 'after'
} catch { L ("ERR "+$_.Exception.Message) }
L 'end'
