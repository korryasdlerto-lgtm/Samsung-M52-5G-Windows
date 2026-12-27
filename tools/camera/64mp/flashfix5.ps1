# Camera library QcDeviceMFT7280.dll v13 -> v14: brighter photos of near objects with flash (see ../flash-20261221/README.md).
#   -Mode install : v14 in place, the v13 file stays next to it as .v13
#   -Mode rollback: puts v13 back (then flashfix4.ps1 -Mode rollback for v12)
#   -Mode state   : only reads
# Run as SYSTEM with the Camera app closed, reboot after it. Log: C:\m52phone\cam\flashfix5.log
param([ValidateSet('install','rollback','state')][string]$Mode='state')
$ErrorActionPreference='Stop'
$log='C:\m52phone\cam\flashfix5.log'; $src='C:\m52phone\cam\cam64\QcDeviceMFT7280-64mp-v14.dll'
$old='0938F0B37C6F81048204F48F38BAC4DE7F80987DD9B5D5C23C3211F1EDB2D8B5'
$new='9D88AAC0BF0C971D9B2B25478E8882B96FC67CA86C79DBB9DA5DF49E379902EC'
$avs=(Get-ItemProperty HKLM:\SYSTEM\CurrentControlSet\Services\qccamavs).ImagePath -replace '^\\SystemRoot',$env:SystemRoot
$f=Join-Path (Split-Path $avs) 'QcDeviceMFT7280.dll'; $keep="$f.v13"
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
    if(Test-Path $keep){ throw '.v13 exists already' }
    Rename-Item $f (Split-Path $keep -Leaf)
    try { Copy-Item $src $f; if((Sum256 $f) -ne $new){ throw 'copy differs' } }
    catch { $e=$_.Exception.Message; if(Test-Path $f){ Rename-Item $f "QcDeviceMFT7280.dll.bad$(Get-Date -f HHmmss)" }; Rename-Item $keep (Split-Path $f -Leaf); throw "$e (old file put back)" }
  }
  if($Mode -eq 'rollback' -and $h -eq $new){
    if((Sum256 $keep) -ne $old){ throw 'old file not found' }
    Rename-Item $f "QcDeviceMFT7280.dll.v14.$(Get-Date -f HHmmss)"; Rename-Item $keep (Split-Path $f -Leaf)
  }
  if($Mode -ne 'state'){ L "library now $((Sum256 $f).Substring(0,8))" }
} catch { L "ERR $($_.Exception.Message)" }
L 'end'
