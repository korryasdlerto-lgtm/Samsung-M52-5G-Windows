# SYSTEM one-shot task. Second step of the front camera kit (needs front32.ps1 -Mode install before it): library v16 without the squares in the
# 6528x4896 viewfinder and video, and reading of the QSC calibration from the memory chip of the front module. The chip is only read.
#   -Mode install : library v16, front sensor driver v2, sensor file v3; makes C:\DPP\QCOM where the library writes what it read. Reboot after it
#   -Mode read    : after the front camera was opened once: turns the text file into C:\m52phone\cam\qsc\imx616-qsc.bin, checks size and -Expect
#                   (crc32), then removes the text file and the empty C:\DPP. Prints no calibration bytes: they belong to this one phone
#   -Mode rollback: library v15, driver v1, sensor file v2. Reboot after it. Needed before front32.ps1 -Mode rollback
#   -Mode state   : only reads. Log: C:\m52phone\cam\qsc16.log. Replaced files stay next to the new ones as .pre16
param([ValidateSet('install','read','rollback','state')][string]$Mode='state',[string]$Expect='')
$ErrorActionPreference='Stop'
$c='C:\m52phone\cam'; $d="$c\qsc16"; $m="$c\m52"; $log="$c\qsc16.log"; $dpp='C:\DPP\QCOM'; $txt="$dpp\gt24c64_imx476_kbuffer_OTP.txt"; $qdir="$c\qsc"
function L($t){ "$(Get-Date -f HH:mm:ss) $t" | Out-File $log -Append }
function Sum256($f){ (Get-FileHash -LiteralPath $f).Hash }
function Svc($n){ (Get-ItemProperty "HKLM:\SYSTEM\CurrentControlSet\Services\$n").ImagePath -replace '^\\SystemRoot',$env:SystemRoot }
$bins=@{
 'com.qti.sensormodule.m52_imx616v3.bin'='8CBDD8566A4E79333E949642B1FBBD3A87352B3CE6665C6781FC83F30BD4BFC0'
 'SCFG_FRONT_M52_IMX616_QSC.bin'='6E2101FA2C6AAF700AB09880FD95CB075ECE6910740C23736D6901D905F180D0'
}
$swap=@(
 @{Name='library';File=(Join-Path (Split-Path (Svc 'QCCamAvs')) 'QcDeviceMFT7280.dll');Src="$d\QcDeviceMFT7280-v16.dll";Old='9A3FC4218DBF430F0A03DFD6FBA853DFB0C963BD89D9E1254DC391E54E98D32F';New='B6490FAE3E2C8AEE3E5F81DD4CE791CA8F171DF6F5BF162E4BC0D28D84623FFE'}
 @{Name='frontdriver';File=(Svc 'CameraFrontSensor');Src="$d\qccamfrontsensor7280-v2.sys";Old='B5D58F9E685A3BA22FC5E428B8EE7D8329BE551007433ABACC552F72EF320A1D';New='0F14628AB3BCFE2A77601A6391EBF21510CDA0F7164F6B2F2FEEC669013607AA'}
)
$r='HKLM:\SYSTEM\CurrentControlSet\Enum\ACPI\QCOM0A06\1a\Device Parameters\Resources'
$scfgOld="$m\SCFG_FRONT_M52_IMX616_32.bin"; $scfgNew="$m\SCFG_FRONT_M52_IMX616_QSC.bin"
function State($w){
  $s=($swap | ForEach-Object { "$($_.Name)=$((Sum256 $_.File).Substring(0,8))" }) -join ' '
  L "$w $s scfg=$(Split-Path (Get-ItemProperty $r).ScfgBinaryPath -Leaf) CAMF=$((Get-PnpDevice -InstanceId 'ACPI\QCOM0A06\1A').Status) text=$(Test-Path $txt) bin=$(Test-Path "$qdir\imx616-qsc.bin")"
}
function Put($x){
  $h=Sum256 $x.File; if($h -eq $x.New){ L "$($x.Name) already"; return }
  $k="$($x.File).pre16"
  if(Test-Path $k){ Rename-Item $k "$(Split-Path $k -Leaf).$(Get-Date -f HHmmss)" }
  Rename-Item $x.File (Split-Path $k -Leaf)
  try { Copy-Item $x.Src $x.File; if((Sum256 $x.File) -ne $x.New){ throw "$($x.Name): copy differs" } }
  catch { if(Test-Path $x.File){ Rename-Item $x.File "$(Split-Path $x.File -Leaf).bad$(Get-Date -f HHmmss)" }; Rename-Item $k (Split-Path $x.File -Leaf); throw }
  L "$($x.Name) -> $($x.New.Substring(0,8))"
}
function Back($x){
  if((Sum256 $x.File) -eq $x.Old){ return }
  $k="$($x.File).pre16"; if(-not (Test-Path $k) -or (Sum256 $k) -ne $x.Old){ throw "$($x.Name): old file not found" }
  Rename-Item $x.File "$(Split-Path $x.File -Leaf).was16.$(Get-Date -f HHmmss)"; Rename-Item $k (Split-Path $x.File -Leaf); L "$($x.Name) back to $($x.Old.Substring(0,8))"
}
function AllBack { Set-ItemProperty $r ScfgBinaryPath $scfgOld; foreach($x in $swap){ Back $x } }
function Private($p,$svc){ # SYSTEM and administrators only; the camera service (LOCAL SERVICE) may write into C:\DPP\QCOM
  $g=@('*S-1-5-18:(OI)(CI)F','*S-1-5-32-544:(OI)(CI)F'); if($svc){ $g+='*S-1-5-19:(OI)(CI)M' }
  & icacls.exe $p /inheritance:r /grant:r $g | Out-Null; if($LASTEXITCODE){ throw "icacls $p" } }
function Crc32($b){ [uint32]$x=4294967295; foreach($v in $b){ $x=$x -bxor $v; for($i=0;$i -lt 8;$i++){ if($x -band 1){ $x=($x -shr 1) -bxor 3988292384 } else { $x=$x -shr 1 } } }; '{0:x8}' -f ($x -bxor 4294967295) }
L "start $Mode $(whoami)"
try {
  State 'before'
  if($Mode -in 'install','rollback'){
    if(Get-Process WindowsCamera -EA 0){ throw 'Camera app is open' }
    if((Get-ItemProperty $r).ScfgBinaryPath -notin $scfgOld,$scfgNew){ throw 'unexpected ScfgBinaryPath: front32 kit not installed?' }
    if(-not (Test-Path $scfgOld)){ throw 'old slot file missing' }
    foreach($x in $swap){ $h=Sum256 $x.File; if($h -notin $x.Old,$x.New){ throw "$($x.Name): unexpected file $($h.Substring(0,8))" } }
  }
  if($Mode -eq 'install'){
    foreach($k in $bins.Keys){ if((Sum256 "$d\$k") -ne $bins[$k]){ throw "hash $k" } }
    foreach($x in $swap){ if((Sum256 $x.Src) -ne $x.New){ throw "hash $($x.Src)" }; if((Get-AuthenticodeSignature $x.Src).Status -ne 'Valid'){ throw "signature $($x.Src)" } }
    foreach($k in $bins.Keys){ if(-not (Test-Path "$m\$k")){ Copy-Item "$d\$k" $m }; if((Sum256 "$m\$k") -ne $bins[$k]){ throw "$m\$k differs" } }
    if(-not (Test-Path $dpp)){ New-Item -ItemType Directory $dpp | Out-Null }; Private $dpp $true
    try { foreach($x in $swap){ Put $x }; Set-ItemProperty $r ScfgBinaryPath $scfgNew }
    catch { $e=$_.Exception.Message; AllBack; throw "$e (everything put back)" }
    State 'after'; L 'reboot needed'
  } elseif($Mode -eq 'rollback'){ AllBack; State 'after'; L 'reboot needed' }
  elseif($Mode -eq 'read'){
    if(-not (Test-Path $txt)){ throw 'no text file: the chip was not read, or the front camera was not opened yet' }
    $t=Get-Content $txt; $n=@($t | Where-Object {$_ -match '^Number of bytes: (\d+)$'}); $b=[byte[]]@($t | Where-Object {$_ -match '^0x[0-9a-f]{2}$'} | ForEach-Object {[Convert]::ToByte($_,16)})
    $crc=Crc32 $b; $same=($b | Select-Object -Unique).Count; L "bytes $($b.Length), header '$n', crc32 $crc, different values $same"
    if($b.Length -ne 1560 -or $same -lt 8){ throw 'not a calibration table; the text file stays' }
    if($Expect -and $crc -ne $Expect.ToLower()){ throw "crc32 is not $Expect; the text file stays" }
    if(-not (Test-Path $qdir)){ New-Item -ItemType Directory $qdir | Out-Null }; Private $qdir $false
    [IO.File]::WriteAllBytes("$qdir\imx616-qsc.bin",$b); if((Crc32 ([IO.File]::ReadAllBytes("$qdir\imx616-qsc.bin"))) -ne $crc){ throw 'saved file differs' }
    L "saved $qdir\imx616-qsc.bin"
    Remove-Item -LiteralPath $txt
    foreach($p in $dpp,'C:\DPP'){ if(-not (Get-ChildItem $p -Force)){ Remove-Item -LiteralPath $p } else { L "$p is not empty, kept" } }
  }
} catch { L "ERR $($_.Exception.Message)" }
L 'end'
