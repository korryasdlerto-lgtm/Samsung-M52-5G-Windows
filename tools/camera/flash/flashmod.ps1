# SYSTEM one-shot task. Main camera S5KGW3: sensor module v5 = v4 (AF265) + flashDriverData, so that CamX sees the flash. Only files and ScfgBinaryPath, no driver.
#   -Mode install : hashes, copies 2 new files to C:\m52phone\cam\m52, ScfgBinaryPath -> SCFG_REAR_M52_S5KGW3_FLASH.bin, restarts CAMS
#   -Mode rollback: ScfgBinaryPath -> SCFG_REAR_M52_S5KGW3_AF265.bin (module v4), restarts CAMS. Files stay. Log: C:\m52phone\flash\flashmod.log
param([ValidateSet('install','rollback')][string]$Mode='install')
$ErrorActionPreference='Stop'
$files=@{'com.qti.sensormodule.m52_s5kgw3v5.bin'='8162321D7CBE6C106D9C6E2209F2EBD8B95EFDA69D385484FB564D4B9E050E7F'; 'SCFG_REAR_M52_S5KGW3_FLASH.bin'='6ADE26F80BF17370004CA58EC9E2F325A155730BC04EAF3599D621B49D3C8A8A'}
$log='C:\m52phone\flash\flashmod.log'; function L($t){ "$(Get-Date -f HH:mm:ss) $t" | Out-File $log -Append }
$id='ACPI\QCOM0A26\15'; $r="HKLM:\SYSTEM\CurrentControlSet\Enum\$id\Device Parameters\Resources"; $d='C:\m52phone\flash\module'
$m='C:\m52phone\cam\m52'; $af="$m\SCFG_REAR_M52_S5KGW3_AF265.bin"; $new="$m\SCFG_REAR_M52_S5KGW3_FLASH.bin"
function State($w){ $p=Get-PnpDevice -InstanceId $id; L "$w CAMS=$($p.Status) $($p.Problem) scfg=$((Get-ItemProperty $r).ScfgBinaryPath)" }
L "start $Mode"
try {
  State 'before'
  if((Get-ItemProperty $r).ScfgBinaryPath -notin $af,$new){ throw 'unexpected ScfgBinaryPath' }
  if(Get-Process WindowsCamera -EA 0){ throw 'Camera app is open' }
  if($Mode -eq 'install'){
    if(-not (Test-Path "$m\com.qti.sensormodule.m52_s5kgw3v4.bin")){ throw 'module v4 missing (rollback target)' }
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
