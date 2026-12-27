# Camera library QcDeviceMFT7280.dll v11 -> v12: photo with flash uses the colour found during the preflash (see ../flash-20261221/README.md).
#   -Mode install : v12 in place, the v11 file stays next to it as .v11
#   -Mode rollback: puts v11 back (then flashfix2.ps1 -Mode rollback for v10)
#   -Mode state   : only reads
# Run as SYSTEM with the Camera app closed, reboot after it. Log: C:\m52phone\cam\flashfix3.log
param([ValidateSet('install','rollback','state')][string]$Mode='state')
$ErrorActionPreference='Stop'
$log='C:\m52phone\cam\flashfix3.log'; $src='C:\m52phone\cam\cam64\QcDeviceMFT7280-64mp-v12.dll'
$old='DFF2E406C9169B7D5AFAFFDB207C3212F8D4D527112273CC7F80E6D898714878'
$new='BF6A6EC39B311DB67D332E6E1E07E3B2CD63F441E02DC4C2F08E0AAA5D2754A1'
$avs=(Get-ItemProperty HKLM:\SYSTEM\CurrentControlSet\Services\qccamavs).ImagePath -replace '^\\SystemRoot',$env:SystemRoot
$f=Join-Path (Split-Path $avs) 'QcDeviceMFT7280.dll'; $keep="$f.v11"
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
    if(Test-Path $keep){ throw '.v11 exists already' }
    Rename-Item $f (Split-Path $keep -Leaf)
    try { Copy-Item $src $f; if((Sum256 $f) -ne $new){ throw 'copy differs' } }
    catch { $e=$_.Exception.Message; if(Test-Path $f){ Rename-Item $f "QcDeviceMFT7280.dll.bad$(Get-Date -f HHmmss)" }; Rename-Item $keep (Split-Path $f -Leaf); throw "$e (old file put back)" }
  }
  if($Mode -eq 'rollback' -and $h -eq $new){
    if((Sum256 $keep) -ne $old){ throw 'old file not found' }
    Rename-Item $f "QcDeviceMFT7280.dll.v12.$(Get-Date -f HHmmss)"; Rename-Item $keep (Split-Path $f -Leaf)
  }
  if($Mode -ne 'state'){ L "library now $((Sum256 $f).Substring(0,8))" }
} catch { L "ERR $($_.Exception.Message)" }
L 'end'
