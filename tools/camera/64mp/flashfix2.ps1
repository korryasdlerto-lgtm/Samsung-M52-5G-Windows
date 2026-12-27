# Camera library QcDeviceMFT7280.dll v10 -> v11: right colours with flash (see ../flash-20261221/README.md).
#   -Mode install : v11 in place, the v10 file stays next to it as .v10
#   -Mode rollback: puts v10 back (then flashfix.ps1 -Mode rollback for v9)
#   -Mode state   : only reads
# Run as SYSTEM with the Camera app closed, reboot after it. Log: C:\m52phone\cam\flashfix2.log
param([ValidateSet('install','rollback','state')][string]$Mode='state')
$ErrorActionPreference='Stop'
$log='C:\m52phone\cam\flashfix2.log'; $src='C:\m52phone\cam\cam64\QcDeviceMFT7280-64mp-v11.dll'
$old='F5F19A44B9FE341812F16AFA1D38AA83E061201CA2C9489866916C9FBBE819CD'
$new='DFF2E406C9169B7D5AFAFFDB207C3212F8D4D527112273CC7F80E6D898714878'
$avs=(Get-ItemProperty HKLM:\SYSTEM\CurrentControlSet\Services\qccamavs).ImagePath -replace '^\\SystemRoot',$env:SystemRoot
$f=Join-Path (Split-Path $avs) 'QcDeviceMFT7280.dll'; $keep="$f.v10"
function L($t){ "$(Get-Date -f HH:mm:ss) $t" | Out-File $log -Append }
function Sum256($p){ (Get-FileHash -LiteralPath $p).Hash }
L "start $Mode $(whoami)"
try {
  $h=Sum256 $f; L "library $($h.Substring(0,8))"
  if($Mode -ne 'state'){
    if(Get-Process WindowsCamera -EA 0){ throw 'Camera app is open' }
    if($h -notin $old,$new){ throw 'unexpected library file' }
  }
  if($Mode -eq 'install' -and $h -eq $old){
    if((Sum256 $src) -ne $new){ throw 'source hash' }
    if(Test-Path $keep){ throw '.v10 exists already' }
    Rename-Item $f (Split-Path $keep -Leaf)
    try { Copy-Item $src $f; if((Sum256 $f) -ne $new){ throw 'copy differs' } }
    catch { $e=$_.Exception.Message; if(Test-Path $f){ Rename-Item $f "QcDeviceMFT7280.dll.bad$(Get-Date -f HHmmss)" }; Rename-Item $keep (Split-Path $f -Leaf); throw "$e (old file put back)" }
  }
  if($Mode -eq 'rollback' -and $h -eq $new){
    if((Sum256 $keep) -ne $old){ throw 'old file not found' }
    Rename-Item $f "QcDeviceMFT7280.dll.v11.$(Get-Date -f HHmmss)"; Rename-Item $keep (Split-Path $f -Leaf)
  }
  if($Mode -ne 'state'){ L "library now $((Sum256 $f).Substring(0,8))" }
} catch { L "ERR $($_.Exception.Message)" }
L 'end'
