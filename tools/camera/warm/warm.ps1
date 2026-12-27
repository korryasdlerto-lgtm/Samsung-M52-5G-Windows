# SYSTEM one-shot task. Main camera: tuning copy without the warm white balance correction (32/64 MP photo, viewfinder and video looked beige).
# Adds two new files to C:\m52phone\cam\m52 and points the main camera's slot to them. No existing file is changed.
#   -Mode install | rollback (both need a reboot after) | state (only reads). Log: C:\m52phone\cam\warm.log
param([ValidateSet('install','rollback','state')][string]$Mode='state')
$ErrorActionPreference='Stop'
$files=[ordered]@{
 'com.qti.tuned.m52_s5kgw3v1.bin'='36D2E141FEE996098C41899A7D53A61EC4462B02FB987929E0D83268E6FE2EB4'
 'SCFG_REAR_M52_S5KGW3_64V7N.bin'='B5425CA15D8BBD3714000BA906A9EAC9BABD7713633D4FE85073997FA1D15759'
}
$d='C:\m52phone\cam\warm'; $m='C:\m52phone\cam\m52'; $log='C:\m52phone\cam\warm.log'
$cams='ACPI\QCOM0A26\15'; $r="HKLM:\SYSTEM\CurrentControlSet\Enum\$cams\Device Parameters\Resources"
$old="$m\SCFG_REAR_M52_S5KGW3_64V7.bin"; $new="$m\SCFG_REAR_M52_S5KGW3_64V7N.bin"
function L($t){ "$(Get-Date -f HH:mm:ss) $t" | Out-File $log -Append }
function Sum256($p){ (Get-FileHash -LiteralPath $p).Hash }
function Slot { (Get-ItemProperty $r).ScfgBinaryPath }
L "start $Mode $(whoami)"
try {
  $now=Slot; L "before CAMS=$((Get-PnpDevice -InstanceId $cams).Status) slot=$(Split-Path $now -Leaf)"
  if($Mode -ne 'state'){
    if(Get-Process WindowsCamera -EA 0){ throw 'Camera app is open' }
    if($now -notin $old,$new){ throw 'unexpected slot file' }
  }
  if($Mode -eq 'install' -and $now -eq $old){
    foreach($f in $files.Keys){ if((Sum256 "$d\$f") -ne $files[$f]){ throw "hash of $f" } }
    foreach($f in $files.Keys){
      if(Test-Path "$m\$f"){ if((Sum256 "$m\$f") -ne $files[$f]){ throw "another $f is in place" } } else { Copy-Item "$d\$f" "$m\$f" }
      if((Sum256 "$m\$f") -ne $files[$f]){ throw "copy of $f differs" }
    }
    Set-ItemProperty $r ScfgBinaryPath $new; if((Slot) -ne $new){ throw 'slot not changed' }
    L 'installed, reboot needed'
  } elseif($Mode -eq 'rollback' -and $now -eq $new){
    if(-not (Test-Path $old)){ throw 'old slot file not found' }
    Set-ItemProperty $r ScfgBinaryPath $old; if((Slot) -ne $old){ throw 'slot not changed' }
    L 'old tuning is back, reboot needed; the two new files stay unused'
  } elseif($Mode -ne 'state'){ L 'nothing to do' }
  L "after slot=$(Split-Path (Slot) -Leaf)"
} catch { L "ERR $($_.Exception.Message)" }
L 'end'
