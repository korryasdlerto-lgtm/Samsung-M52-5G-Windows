# SYSTEM one-shot task. S5KGW3: exposure registers are high byte first, so the DLL patch c19fc549 (low byte first) was wrong.
#   -Mode install : QcDeviceMFT7280.dll c19fc549 -> d7723e5d (the copy C:\m52phone\cam\QcDeviceMFT7280-nolossy.dll); the old file is kept as .gw3le
#   -Mode rollback: back to c19fc549. Only this one file changes. Log: C:\m52phone\cam\dllbe.log
param([ValidateSet('install','rollback')][string]$Mode='install')
$ErrorActionPreference='Stop'
$log='C:\m52phone\cam\dllbe.log'; function L($t){ "$(Get-Date -f HH:mm:ss) $t" | Out-File $log -Append }
$be='D7723E5DCACE7ACFCE2ABD72BDE487C4BCC5C153D0730B5957E173FB4FCBA4BE'; $le='C19FC54936ADB05779A0946B3FA3A78CF5C599D1BF56BE0637EB9C2D7DFABB98'
L "start $Mode $(whoami)"
try {
  if(Get-Process WindowsCamera -EA 0){ throw 'close the Camera app' }
  $avs=(Get-ItemProperty HKLM:\SYSTEM\CurrentControlSet\Services\qccamavs).ImagePath -replace '^\\SystemRoot',$env:SystemRoot
  $dll=Join-Path (Split-Path $avs) 'QcDeviceMFT7280.dll'
  if($Mode -eq 'install'){ $from=$le; $to=$be; $src='C:\m52phone\cam\QcDeviceMFT7280-nolossy.dll'; $keep='gw3le' }
  else { $from=$be; $to=$le; $src='C:\m52phone\cam\main\QcDeviceMFT7280-gw3.dll'; $keep='gw3be' }
  $h=(Get-FileHash $dll).Hash
  if($h -eq $to){ L 'already' } else {
    if($h -ne $from){ throw "unexpected dll $h" }; if((Get-FileHash $src).Hash -ne $to){ throw "source $src" }
    $k="$dll.$keep"; if(Test-Path $k){ $k="$k.$(Get-Date -f HHmmss)" }
    Rename-Item $dll (Split-Path $k -Leaf)
    try { Copy-Item $src $dll; if((Get-FileHash $dll).Hash -ne $to){ throw 'copy' } }
    catch { if(Test-Path $dll){ Rename-Item $dll "$(Split-Path $dll -Leaf).bad$(Get-Date -f HHmmss)" }; Rename-Item $k (Split-Path $dll -Leaf); throw }
  }
  L "dll $((Get-FileHash $dll).Hash.Substring(0,8)) owner $((Get-Acl $dll).Owner)"
} catch { L ("ERR "+$_.Exception.Message) }
L 'end'
