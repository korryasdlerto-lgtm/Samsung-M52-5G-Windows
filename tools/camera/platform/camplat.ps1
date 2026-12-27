# SYSTEM one-shot task. qccamplatform7280.sys -> CCI fix (no access to the registers of a closed CCI core, bugcheck 0xD1 at +0xdc10).
#   -Mode install : the original stays next to it as .orig     -Mode rollback : puts the original back     -Mode state : only reads
# Works after a reboot. If Windows does not start: in TWRP, in the folder of $f, rename qccamplatform7280.sys away and .orig to qccamplatform7280.sys.
param([ValidateSet('install','rollback','state')][string]$Mode='state')
$ErrorActionPreference='Stop'
$log='C:\m52phone\cam\camplat.log'; function L($t){ "$(Get-Date -f HH:mm:ss) $t" | Out-File $log -Append }
$dir='C:\Windows\System32\DriverStore\FileRepository\qccamplatform7280.inf_arm64_863e49b44d0c6b43'
$f="$dir\qccamplatform7280.sys"; $o="$f.orig"; $src='C:\m52phone\cam\qccamplatform7280-ccifix.sys'
$old='8D4E3DC9B53041E6F1B101D5B2A93BCB42D16E7B93ACF4F445E684DDE45BC211'
$new='23E8FF3B05C19CF7184ECC91B7C620A9494172646C71AF93C4ACB22CF9BFAC69'
function Sum256($p){ (Get-FileHash -LiteralPath $p).Hash }
function Swap($from,$want){
  $was="qccamplatform7280.sys.was-$(Get-Date -f HHmmss)"; Rename-Item $f $was
  try { Copy-Item $from $f; if((Sum256 $f) -ne $want){ throw 'copy' } }
  catch { if(Test-Path $f){ Remove-Item $f }; Rename-Item "$dir\$was" 'qccamplatform7280.sys'; throw }
}
L "start $Mode $(whoami)"
try {
  $h=Sum256 $f; L "before $($h.Substring(0,16))"
  if($Mode -ne 'state' -and (Get-Process WindowsCamera -EA 0)){ throw 'Camera app is open' }
  if($Mode -eq 'install' -and $h -ne $new){
    if($h -ne $old){ throw 'unexpected installed file' }
    if((Sum256 $src) -ne $new){ throw 'source hash' }
    if(-not (Test-Path $o)){ Copy-Item $f $o }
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
