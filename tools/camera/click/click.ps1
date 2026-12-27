# SYSTEM one-shot task. Main camera driver without the click of the lens (qccamrearsensor7280.sys v5 instead of 1.0.3.0). Only this file is replaced.
#   -Mode install | rollback (both need a reboot after) | state (only reads). Log: C:\m52phone\cam\click.log. The old file stays next to the new one as .preclick
param([ValidateSet('install','rollback','state')][string]$Mode='state')
$ErrorActionPreference='Stop'
$Old='E1D0D3CEC8C225E17E79761EA3B95F77D1D8586940F03E73F950AD95DAF40B8B'; $New='1B335DE0676547FF5997068827CA7A8648846889B61A156B1DA53BDF1CCE9ED7'
$src='C:\m52phone\cam\click\qccamrearsensor7280-v5.sys'; $log='C:\m52phone\cam\click.log'
function L($t){ "$(Get-Date -f HH:mm:ss) $t" | Out-File $log -Append }
function Sum256($p){ (Get-FileHash -LiteralPath $p).Hash }
L "start $Mode $(whoami)"
try {
  $f=(Get-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Services\CameraRearSensor').ImagePath -replace '^\\SystemRoot',$env:SystemRoot
  $leaf=Split-Path $f -Leaf; $k="$f.preclick"; $h=Sum256 $f
  L "before driver=$($h.Substring(0,8)) CAMS=$((Get-PnpDevice -InstanceId 'ACPI\QCOM0A26\15').Status) backup=$(Test-Path $k)"
  if($Mode -ne 'state'){
    if(Get-Process WindowsCamera -EA 0){ throw 'Camera app is open' }
    if($h -notin $Old,$New){ throw 'unexpected driver file' }
  }
  if($Mode -eq 'install' -and $h -eq $Old){
    if((Sum256 $src) -ne $New){ throw 'hash of the new file' }
    if((Get-AuthenticodeSignature $src).Status -ne 'Valid'){ throw 'signature of the new file' }
    if(Test-Path $k){ Rename-Item $k "$leaf.preclick.$(Get-Date -f HHmmss)" }
    Rename-Item $f "$leaf.preclick"
    try { Copy-Item $src $f; if((Sum256 $f) -ne $New){ throw 'copy differs' } }
    catch { if(Test-Path $f){ Rename-Item $f "$leaf.bad$(Get-Date -f HHmmss)" }; Rename-Item $k $leaf; throw }
    L 'installed, reboot needed'
  } elseif($Mode -eq 'rollback' -and $h -eq $New){
    if(-not (Test-Path $k) -or (Sum256 $k) -ne $Old){ throw 'old file not found' }
    Rename-Item $f "$leaf.wasclick.$(Get-Date -f HHmmss)"; Rename-Item $k $leaf; L 'old driver is back, reboot needed'
  } elseif($Mode -ne 'state'){ L 'nothing to do' }
  L "after driver=$((Sum256 $f).Substring(0,8))"
} catch { L "ERR $($_.Exception.Message)" }
L 'end'
