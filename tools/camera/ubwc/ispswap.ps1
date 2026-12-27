# SYSTEM one-shot task. qccamisp7280.sys -> UBWC8 patch; original kept as .orig. -Mode rollback restores it. Works after a reboot.
param([string]$Mode='install')
$log='C:\m52phone\cam\ispswap.log'; "start $(Get-Date -f HH:mm:ss) $Mode $(whoami)" | Out-File $log
$f='C:\Windows\System32\DriverStore\FileRepository\qccamisp7280.inf_arm64_29dbb9a2db83bc82\qccamisp7280.sys'; $o="$f.orig"
$src='C:\m52phone\cam\qccamisp7280-ubwc8.sys'
$old='60869DB54170593B387012EEB3A7740D692BC1758C4FEF045F56619F510CD4D8'
$new='99EBAEB30E8A1C3DAA58D933CC0C37E1EE0F2C23E9107F86A0725455BADA3DCF'
try {
  $h=(Get-FileHash $f).Hash
  if($Mode -eq 'rollback'){
    if((Get-FileHash $o).Hash -ne $old){throw 'orig hash'}
    if($h -ne $old){ Rename-Item $f ("qccamisp7280.sys.ubwc8-"+(Get-Date -f HHmmss)) -EA Stop; Copy-Item $o $f -EA Stop }
  } else {
    if((Get-FileHash $src).Hash -ne $new){throw 'source hash'}
    if($h -eq $new){'already new'|Out-File $log -Append}
    else {
      if($h -ne $old){throw "installed file unexpected $h"}
      if(Test-Path $o){throw '.orig already exists'}
      Rename-Item $f 'qccamisp7280.sys.orig' -EA Stop
      try { Copy-Item $src $f -EA Stop } catch { if(-not (Test-Path $f)){Rename-Item $o 'qccamisp7280.sys'}; throw }
    }
  }
  "now $((Get-FileHash $f).Hash.Substring(0,16)) sig $((Get-AuthenticodeSignature $f).Status)" | Out-File $log -Append
  if(Test-Path $o){"orig $((Get-FileHash $o).Hash.Substring(0,16))" | Out-File $log -Append}
} catch { "ERR "+$_.Exception.Message | Out-File $log -Append }
"end $(Get-Date -f HH:mm:ss)" | Out-File $log -Append
