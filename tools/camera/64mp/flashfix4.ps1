# Camera library QcDeviceMFT7280.dll v12 -> v13: brighter photos with flash, less violet (see ../flash-20261221/README.md).
#   -Mode install : v13 in place, the v12 file stays next to it as .v12
#   -Mode rollback: puts v12 back (then flashfix3.ps1 -Mode rollback for v11)
#   -Mode state   : only reads
# Run as SYSTEM with the Camera app closed, reboot after it. Log: C:\m52phone\cam\flashfix4.log
param([ValidateSet('install','rollback','state')][string]$Mode='state')
$ErrorActionPreference='Stop'
$log='C:\m52phone\cam\flashfix4.log'; $src='C:\m52phone\cam\cam64\QcDeviceMFT7280-64mp-v13.dll'
$old='BF6A6EC39B311DB67D332E6E1E07E3B2CD63F441E02DC4C2F08E0AAA5D2754A1'
$new='0938F0B37C6F81048204F48F38BAC4DE7F80987DD9B5D5C23C3211F1EDB2D8B5'
$avs=(Get-ItemProperty HKLM:\SYSTEM\CurrentControlSet\Services\qccamavs).ImagePath -replace '^\\SystemRoot',$env:SystemRoot
$f=Join-Path (Split-Path $avs) 'QcDeviceMFT7280.dll'; $keep="$f.v12"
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
    if(Test-Path $keep){ throw '.v12 exists already' }
    Rename-Item $f (Split-Path $keep -Leaf)
    try { Copy-Item $src $f; if((Sum256 $f) -ne $new){ throw 'copy differs' } }
    catch { $e=$_.Exception.Message; if(Test-Path $f){ Rename-Item $f "QcDeviceMFT7280.dll.bad$(Get-Date -f HHmmss)" }; Rename-Item $keep (Split-Path $f -Leaf); throw "$e (old file put back)" }
  }
  if($Mode -eq 'rollback' -and $h -eq $new){
    if((Sum256 $keep) -ne $old){ throw 'old file not found' }
    Rename-Item $f "QcDeviceMFT7280.dll.v13.$(Get-Date -f HHmmss)"; Rename-Item $keep (Split-Path $f -Leaf)
  }
  if($Mode -ne 'state'){ L "library now $((Sum256 $f).Substring(0,8))" }
} catch { L "ERR $($_.Exception.Message)" }
L 'end'
