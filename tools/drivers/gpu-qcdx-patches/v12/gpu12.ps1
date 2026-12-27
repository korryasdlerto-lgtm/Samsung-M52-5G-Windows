# SYSTEM one-shot task. Display driver qcdxkm7280.sys v11 -> v12 (patch 12: panel off at the ear, DCS 28h/29h).
#   -Mode install : .v9 stays as it is    -Mode rollback : puts v9 back     -Mode state : only reads
# Works after a reboot. Black screen but Windows answers over ssh: run -Mode rollback and reboot. Windows does not start: rollback-v12.sh in TWRP.
param([ValidateSet('install','rollback','state')][string]$Mode='state')
$ErrorActionPreference='Stop'
$log='C:\m52phone\gpu\gpu12.log'; function L($t){ "$(Get-Date -f HH:mm:ss) $t" | Out-File $log -Append }
$dir='C:\Windows\System32\DriverStore\FileRepository\qcdx7280.inf_arm64_20f8921c0008c0c3'
$f="$dir\qcdxkm7280.sys"; $o="$f.v9"; $src='C:\m52phone\gpu\qcdxkm7280-v12.sys'
$old='683AFFFED0C11362EAE85EB1B75C3DC9569A76AE3EFA7FF738D0C959A2EB2669'
$new='CAF1D1798F2F4851507D4D59B6E638997E15AA53D4B8A888CE84EE9093439499'
function Sum256($p){ (Get-FileHash -LiteralPath $p).Hash }
function Swap($from,$want){
  $was="qcdxkm7280.sys.was-$(Get-Date -f HHmmss)"; Rename-Item $f $was
  try { Copy-Item $from $f; if((Sum256 $f) -ne $want){ throw 'copy' } }
  catch { if(Test-Path $f){ Remove-Item $f }; Rename-Item "$dir\$was" 'qcdxkm7280.sys'; throw }
}
L "start $Mode $(whoami)"
try {
  $h=Sum256 $f; L "before $($h.Substring(0,16))"
  if($Mode -eq 'install' -and $h -ne $new){
    if($h -ne $old -and $h -ne 'B5BA2CB2B253C2E8AEFBB4632DA82F45D6E33D27CFF81C69848717394CE9874D'){ throw 'unexpected installed file' }
    if((Sum256 $src) -ne $new){ throw 'source hash' }
    if(-not (Test-Path $o) -and $h -eq $old){ Copy-Item $f $o }
    if((Sum256 $o) -ne $old){ throw '.v9 differs' }
    Swap $src $new
  }
  if($Mode -eq 'rollback' -and $h -ne $old){
    if((Sum256 $o) -ne $old){ throw '.v9 differs' }
    Swap $o $old
  }
  L "now $((Sum256 $f).Substring(0,16)) sig $((Get-AuthenticodeSignature $f).Status)"
  if($Mode -ne 'state'){ L 'reboot needed' }
} catch { L ('ERR '+$_.Exception.Message) }
L 'end'
