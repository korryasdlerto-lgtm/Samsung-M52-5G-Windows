# SYSTEM one-shot task. Graphics library qcdx11arm64xum7280.dll: original -> copy without hardware VP9 decoding.
#   -Mode install : keeps the original as .orig     -Mode rollback : puts it back     -Mode state : only reads
# Works after a reboot. Screen problems but Windows answers over ssh: -Mode rollback and reboot.
param([ValidateSet('install','rollback','state')][string]$Mode='state')
$ErrorActionPreference='Stop'
$log='C:\m52phone\gpu\umd1.log'; function L($t){ "$(Get-Date -f HH:mm:ss) $t" | Out-File $log -Append }
$dir='C:\Windows\System32\DriverStore\FileRepository\qcdx7280.inf_arm64_20f8921c0008c0c3'
$f="$dir\qcdx11arm64xum7280.dll"; $o="$f.orig"; $src='C:\m52phone\gpu\qcdx11arm64xum7280-novp9.dll'
$old='5C4E48C863573FD388F8C72A288CA79C8C7B446AE71016DB8B640669898A1829'
$new='2457E118C2CDB69443870B139BB4A0E2A3E41DDF81D65776103503253413F2DF'
function Sum256($p){ (Get-FileHash -LiteralPath $p).Hash }
function Swap($from,$want){
  $was="qcdx11arm64xum7280.dll.was-$(Get-Date -f HHmmss)"; Rename-Item $f $was
  try { Copy-Item $from $f; if((Sum256 $f) -ne $want){ throw 'copy' } }
  catch { if(Test-Path $f){ Remove-Item $f }; Rename-Item "$dir\$was" 'qcdx11arm64xum7280.dll'; throw }
}
L "start $Mode $(whoami)"
try {
  $h=Sum256 $f; L "before $($h.Substring(0,16))"
  if($Mode -eq 'install' -and $h -ne $new){
    if($h -ne $old){ throw 'unexpected installed file' }
    if((Sum256 $src) -ne $new){ throw 'source hash' }
    if(-not (Test-Path $o) -and $h -eq $old){ Copy-Item $f $o }
    if((Sum256 $o) -ne $old){ throw '.orig differs' }
    Swap $src $new
  }
  if($Mode -eq 'rollback' -and $h -ne $old){
    if((Sum256 $o) -ne $old){ throw '.orig differs' }
    Swap $o $old
  }
  L "now $((Sum256 $f).Substring(0,16)) sig $((Get-AuthenticodeSignature $f).Status)"
  if($Mode -ne 'state'){ L 'reboot needed' }
} catch { L ('ERR '+$_.Exception.Message) }
L 'end'
