# SYSTEM one-shot task. Camera library v18: the tint correction runs for the 32/64 MP photo of the main camera (green centre, pink edges).
# Needs qsc17.ps1 -Mode install (library v17) before it. Only the library is replaced.
#   -Mode install | rollback (both need a reboot after) | state (only reads). Log: C:\m52phone\cam\tint18.log. The old file stays next to the new one as .pre18
param([ValidateSet('install','rollback','state')][string]$Mode='state')
$ErrorActionPreference='Stop'
$Old='24F00F988A8B8CEE755AE4712D6E36979CFB42FB1E879775A5FD3338CFCDC212'; $New='77A0BEF0F5507DC5C119A6125B15B06A69F94D85C4BEB1C5B957DD86E5D4639E'
$src='C:\m52phone\cam\tint18\QcDeviceMFT7280-v18.dll'; $log='C:\m52phone\cam\tint18.log'
function L($t){ "$(Get-Date -f HH:mm:ss) $t" | Out-File $log -Append }
function Sum256($p){ (Get-FileHash -LiteralPath $p).Hash }
L "start $Mode $(whoami)"
try {
  $avs=(Get-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Services\QCCamAvs').ImagePath -replace '^\\SystemRoot',$env:SystemRoot
  $f=Join-Path (Split-Path $avs) 'QcDeviceMFT7280.dll'
  $leaf=Split-Path $f -Leaf; $k="$f.pre18"; $h=Sum256 $f
  L "before library=$($h.Substring(0,8)) CAMF=$((Get-PnpDevice -InstanceId 'ACPI\QCOM0A06\1A').Status) backup=$(Test-Path $k)"
  if($Mode -ne 'state'){
    if(Get-Process WindowsCamera -EA 0){ throw 'Camera app is open' }
    if($h -notin $Old,$New){ throw 'unexpected library file' }
  }
  if($Mode -eq 'install' -and $h -eq $Old){
    if((Sum256 $src) -ne $New){ throw 'hash of the new file' }
    if((Get-AuthenticodeSignature $src).Status -ne 'Valid'){ throw 'signature of the new file' }
    if(Test-Path $k){ Rename-Item $k "$leaf.pre18.$(Get-Date -f HHmmss)" }
    Rename-Item $f "$leaf.pre18"
    try { Copy-Item $src $f; if((Sum256 $f) -ne $New){ throw 'copy differs' } }
    catch { if(Test-Path $f){ Rename-Item $f "$leaf.bad$(Get-Date -f HHmmss)" }; Rename-Item $k $leaf; throw }
    L 'installed, reboot needed'
  } elseif($Mode -eq 'rollback' -and $h -eq $New){
    if(-not (Test-Path $k) -or (Sum256 $k) -ne $Old){ throw 'old file not found' }
    Rename-Item $f "$leaf.was18.$(Get-Date -f HHmmss)"; Rename-Item $k $leaf; L 'old library is back, reboot needed'
  } elseif($Mode -ne 'state'){ L 'nothing to do' }
  L "after library=$((Sum256 $f).Substring(0,8))"
} catch { L "ERR $($_.Exception.Message)" }
L 'end'
