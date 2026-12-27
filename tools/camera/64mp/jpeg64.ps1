# JPEG library of the camera (QcWICEncoder7280.dll): allows a thumbnail for images wider than 8191 pixels, needed for the 64 MP photo (9248x6936).
#   -Mode install : puts the patched library in place, the old file stays next to it as .pre64
#   -Mode rollback: puts the old file back
#   -Mode state   : only reads
# Run as SYSTEM with the Camera app closed. No reboot needed. Log: C:\m52phone\cam\jpeg64.log
param([ValidateSet('install','rollback','state')][string]$Mode='state')
$ErrorActionPreference='Stop'
$log='C:\m52phone\cam\jpeg64.log'; $src='C:\m52phone\cam\cam64\QcWICEncoder7280-64mp.dll'
$f='C:\Windows\System32\DriverStore\FileRepository\qccamjpege7280.inf_arm64_50f4d844e5ed5984\QcWICEncoder7280.dll'; $keep="$f.pre64"
$old='3CBA19EB8469C6F982E68F90896CADF09DA9327B4B9C29CAA81D58F58394FD77'
$new='DB9A33DA6EFF9526E9165E7993B1BD6DA6A318543574052EA9235BBEF58D1B15'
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
    if(Test-Path $keep){ throw '.pre64 exists already' }
    Rename-Item $f (Split-Path $keep -Leaf)
    try { Copy-Item $src $f; if((Sum256 $f) -ne $new){ throw 'copy differs' } }
    catch { $e=$_.Exception.Message; if(Test-Path $f){ Rename-Item $f "QcWICEncoder7280.dll.bad$(Get-Date -f HHmmss)" }; Rename-Item $keep (Split-Path $f -Leaf); throw "$e (old file put back)" }
  }
  if($Mode -eq 'rollback' -and $h -eq $new){
    if((Sum256 $keep) -ne $old){ throw 'old file not found' }
    Rename-Item $f "QcWICEncoder7280.dll.was64.$(Get-Date -f HHmmss)"; Rename-Item $keep (Split-Path $f -Leaf)
  }
  if($Mode -ne 'state'){ L "library now $((Sum256 $f).Substring(0,8))" }
} catch { L "ERR $($_.Exception.Message)" }
L 'end'
