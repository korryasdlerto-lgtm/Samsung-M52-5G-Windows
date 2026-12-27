# SYSTEM one-shot task. Main camera S5KGW3: trial of the 64 MP mode (9248x6936, 10 fps). Reboot after install and after rollback.
#   -Mode probe   : loads m52fuse once (reads one word of the chip fuses, writes nothing to hardware), removes the service, result -> cam64-fuse.txt
#   -Mode install : only when probe said "binning allowed". Sensor file v6 (or -Variant 7), qccamisp7280.sys and QcDeviceMFT7280.dll copies, folder raw.
#                   The old files stay next to the new ones as .pre64
#   -Mode rollback: sensor file v5, old driver and old library. New files stay
#   -Mode state   : only reads
# Variant 6: the mode is declared with its real 10.01 fps. Variant 7: declared as 30 fps, for the case that the Camera app never picks variant 6.
# cam64-v2.ps1: library v2 (6 raw buffers instead of 16 for the 64 MP frame); it may replace library v1. If install fails, everything goes back to the state before the trial.
# cam64-v3.ps1: also qccamavs7280.sys with 1 buffer instead of 4 for pools with buffers of 64 MiB and more (9248x6936 raw and develop output).
# cam64-v11.ps1: qccamavs7280.sys v5 also offers 9248x6936 (64 MP, 5 fps) in the photo list; install adds this size to the photo profiles of the main camera, rollback puts the profiles back.
# cam64-v10.ps1: qccamavs7280.sys v4 also starts the photo job itself after moving the pixels; library v9 does not wait any more (with v8 the photo never finished).
# cam64-v9.ps1: qccamavs7280.sys v3 moves the pixels of a 64 MP photo itself (the raw frame is in a buffer of that driver), library v8 only sends the photo job after that.
# cam64-v8.ps1: library v7: as v6, but without the cache instruction that Windows forbids for programs (remosaic in its own thread, lens shading sizes only for the 64 MP mode) and sensor file v7 by default; first runs test64-speed.exe.
# cam64-v6.ps1: library v5 (the photo job waits for the raw frame, then remosaic) and sensor file v8 (full array 9248x6936, binning 2x2 for the ordinary modes: lens shading fix).
#                It may replace the older trial files; rollback goes back to the state before the whole trial.
# If Windows does not start after install: in TWRP, in the folder of qccamavs7280.sys, rename it away and rename qccamavs7280.sys.pre64 to qccamavs7280.sys.
# Log: C:\m52phone\cam\cam64.log
param([ValidateSet('probe','install','rollback','state')][string]$Mode='state',[ValidateSet('6','7','8')][string]$Variant='7')
$ErrorActionPreference='Stop'
$c='C:\m52phone\cam'; $d="$c\cam64"; $m="$c\m52"; $log="$c\cam64.log"; $fuse="$c\cam64-fuse.txt"; $raw="$c\raw"
function L($t){ "$(Get-Date -f HH:mm:ss) $t" | Out-File $log -Append }
function Sum256($f){ (Get-FileHash -LiteralPath $f).Hash }
$files=@{
 'com.qti.sensormodule.m52_s5kgw3v6.bin'='428E3ACA581F6117887397306CCCE48C2FA507678D3FADF726B5CCA715384B39'
 'com.qti.sensormodule.m52_s5kgw3v7.bin'='D5BA16B03B382DB9DA709DF0E3FE9BE9F81143FCD23B5BE53FBF1E41FF1D3F69'
 'com.qti.sensormodule.m52_s5kgw3v8.bin'='94C9035A34C60AF385B7B88930F28B5FA3D8379E64CD0FD18689A34B7B0AB93D'
 'SCFG_REAR_M52_S5KGW3_64V8.bin'='50EBAFEDB5408EFBD8A173F4608EC3E1E670DBE893075C77B13B1980200C3D36'
 'SCFG_REAR_M52_S5KGW3_64V6.bin'='0A54AC5E3064AA20A74FC667861932520997A5F69A8933C8A1DA3E3CF75FB686'
 'SCFG_REAR_M52_S5KGW3_64V7.bin'='FE76757EC16DC33B9BB7D4328FFC35C0A409E71E941E798F85D404D47C35C0F6'
 'qccamisp7280-64mp.sys'='DE96B633970E5F68F1F87E3BEE37D07CE9B238C044FA59C5ED11EDBDEB7189E3'
 'QcDeviceMFT7280-64mp-v9.dll'='6153C5B5745351CD17433507861A9C817F045B9C8666FFC20651ED3927BCEC1B'
 'qccamavs7280-64mp-v5.sys'='27EAEFC8E3C988C9CA3D90759CD4FBEDB083190DB2BF2E6A136BDF33152CB768'
 'm52fuse.sys'='54D468DB4FC4216193BF6053E3156E6CB04A4F536C6879CAC2F991EFCAF30096'
}
$avs=(Get-ItemProperty HKLM:\SYSTEM\CurrentControlSet\Services\qccamavs).ImagePath -replace '^\\SystemRoot',$env:SystemRoot
$dll=@{Name='library';File=(Join-Path (Split-Path $avs) 'QcDeviceMFT7280.dll');Old='5F1F011F6FB05FE1863F68DB6A71C5CCE176B17F6C84EC75EB0BA1164821BA2D';New=$files['QcDeviceMFT7280-64mp-v9.dll'];V1=@('C9217051BEC170E07F8D502093F158719F49E470834A0AFEAD169A88917DD9D6','2ACCEE509F531B235DEBF1A7BF8303077A8D89F968F2D957652A6C50EA1625E7','948C6F26AD012DC02F656A6D84F700F4835FD507FBA89067B26B47DFF1AF10B0','EF7A5F012CE0918A6B0651661772A5E1D14608A8F799932DD85DDC8802093043','53044AAF86F391A296206EDAFFB0338CF180AB44F43325A7BBA3787A08C408B5','6D7099A6D69016CD054AD0CA4A7206AFA88C38A5839D80C330F908EA87A64E40','51B9006076087BF2991D12BBDE19B67793311126B7947B67FC93F59867D69306');Src="$d\QcDeviceMFT7280-64mp-v9.dll"}
$drv=@{Name='avstream';File=$avs;Old='BB5C610AA4A33D2354C7C15E566AEEF035457CB36490CEB3CDB80AD3FA1E2D76';New=$files['qccamavs7280-64mp-v5.sys'];V1=@('41526F35DD9E16C8D671776DCB1CA227614E9CE7B989F718CE8E5306A732E1A3','947FEFC7E2B84C7EF41CB17F1440A25FB20AF1030CEFD825806B60B6EDFB79F4','510FB518945625AA46452ACFC4BA693845051A31D4A7E388C87BEB15F3493F7A','C9C527478192641F30C14E007EE9F1450EE43B6AD49C9E08C594BC157FD02598');Src="$d\qccamavs7280-64mp-v5.sys"}
$isp=@{Name='isp';File='C:\Windows\System32\DriverStore\FileRepository\qccamisp7280.inf_arm64_29dbb9a2db83bc82\qccamisp7280.sys';Old='99EBAEB30E8A1C3DAA58D933CC0C37E1EE0F2C23E9107F86A0725455BADA3DCF';New=$files['qccamisp7280-64mp.sys'];Src="$d\qccamisp7280-64mp.sys"}
$cams='ACPI\QCOM0A26\15'; $r="HKLM:\SYSTEM\CurrentControlSet\Enum\$cams\Device Parameters\Resources"
$v5="$m\SCFG_REAR_M52_S5KGW3_FLASH.bin"; $v64=@("$m\SCFG_REAR_M52_S5KGW3_64V6.bin","$m\SCFG_REAR_M52_S5KGW3_64V7.bin","$m\SCFG_REAR_M52_S5KGW3_64V8.bin")
function State($w){
  $p=Get-PnpDevice -InstanceId $cams; $fs='not read'; if(Test-Path $fuse){ $fs=Get-Content $fuse }; $rs='none'; if(Test-Path "$raw\m52raw6e.bin"){ $rs=(Get-Item "$raw\m52raw6e.bin").Length }
  L "$w CAMS=$($p.Status) $($p.Problem) scfg=$(Split-Path (Get-ItemProperty $r).ScfgBinaryPath -Leaf) library=$((Sum256 $dll.File).Substring(0,8)) isp=$((Sum256 $isp.File).Substring(0,8)) avstream=$((Sum256 $drv.File).Substring(0,8)) freeMB=$([int]((Get-CimInstance Win32_OperatingSystem).FreePhysicalMemory/1024)) fuse=$fs raw=$rs"
}
# puts $src (hash $want) in place of $x.File; the replaced file is kept under a new name
function Swap($x,$want,$src,$keep){
  $h=Sum256 $x.File
  if($h -eq $want){ L "$($x.Name) already"; return }
  if($h -notin (@($x.Old,$x.New)+@($x.V1) | Where-Object {$_})){ throw "$($x.Name): unexpected file $h" }
  if((Sum256 $src) -ne $want){ throw "$($x.Name): source hash" }
  $k="$($x.File).$keep"; if(Test-Path $k){ $k="$k.$(Get-Date -f HHmmss)" }
  Rename-Item $x.File (Split-Path $k -Leaf)
  try { Copy-Item $src $x.File; if((Sum256 $x.File) -ne $want){ throw "$($x.Name): copy" } }
  catch { if(Test-Path $x.File){ Rename-Item $x.File "$(Split-Path $x.File -Leaf).bad$(Get-Date -f HHmmss)" }; Rename-Item $k (Split-Path $x.File -Leaf); throw }
  L "$($x.Name) -> $($want.Substring(0,8))"
}
function Back($x){
  if((Sum256 $x.File) -eq $x.Old){ return }
  $k=Get-ChildItem "$($x.File).pre64*" | Where-Object {(Sum256 $_.FullName) -eq $x.Old} | Select-Object -First 1
  if(-not $k){ throw "$($x.Name): old file not found" }
  Swap $x $x.Old $k.FullName 'was64'
}
# photo profiles of the main camera: 9248x6936 at 5 fps is added to the two photo profiles; in PhotoSequence the 6652x4928 5 fps line (gone from the driver list) becomes 4000x3000
$psave="$c\cam64-profiles-before.json"; $hk=[Microsoft.Win32.Registry]::LocalMachine
function ProfileKeys { foreach($k in '{e5323777-f976-4f5b-9b55-b94699c46e44}','{65e8773d-8f56-11d0-a3b9-00a0c9223196}','{6994ad05-93ef-11d0-a3cc-00a0c9223196}'){
  $b="SYSTEM\CurrentControlSet\Control\DeviceClasses\$k"; $bk=$hk.OpenSubKey($b); if(-not $bk){ continue }
  foreach($n in $bk.GetSubKeyNames()){ if($n -like '*QCOM_AVStream_7280*'){ $x="$b\$n\#{5584F823-3830-4CFD-947F-78DE17A8B14C}\Device Parameters\Profiles"; if($hk.OpenSubKey($x)){ $x } } } } }
function ProfilePlan { foreach($p in ProfileKeys){ foreach($q in $hk.OpenSubKey($p).GetSubKeyNames()){
  $k=$hk.OpenSubKey("$p\$q"); $names=@($k.GetValueNames() | Where-Object {$_ -match '^MTF\d+$'}); $vals=@($names | ForEach-Object {[string]$k.GetValue($_)})
  if($q -match '^KSCAMERAPROFILE_(HighQualityPhoto|BalancedVideoAndPhoto),20$' -and ($vals -match '^Pin1:.*RES==6652, *4928;') -and -not ($vals -match 'RES==9248, *6936;')){
    $i=0; while($names -contains "MTF$i"){ $i++ }; if($i -ne $names.Count){ throw "profile $q has a gap" }
    [pscustomobject]@{Path="$p\$q";Name="MTF$i";Old=$null;New='Pin1:((RES==9248, 6936;FRT==50,10;SUT==NV12))'} }
  if($q -eq 'KSCAMERAPROFILE_PhotoSequence,20'){ foreach($n in $names){ $v=[string]$k.GetValue($n); if($v -match '^Pin1:.*RES==6652, *4928;'){ [pscustomobject]@{Path="$p\$q";Name=$n;Old=$v;New=($v -replace 'RES==6652, *4928;','RES==4000, 3000;')} } } }
  $k.Close() } } }
function ProfilesOn {
  $o=@(ProfilePlan); L "profiles to change: $($o.Count)"; if(-not $o.Count){ if(Test-Path $psave){ return }; throw 'main camera profiles not found' }
  if(-not (Test-Path $psave)){ ConvertTo-Json @($o) | Set-Content $psave -Encoding UTF8 }
  foreach($x in $o){ $k=$hk.OpenSubKey($x.Path,$true); $k.SetValue($x.Name,$x.New,'String'); $k.Close(); L "  $(Split-Path $x.Path -Leaf) $($x.Name) = $($x.New)" }
}
function ProfilesBack { if(Test-Path $psave){ $o=@(Get-Content $psave -Raw | ConvertFrom-Json | ForEach-Object {$_})
  foreach($x in $o){ $k=$hk.OpenSubKey($x.Path,$true); if($k){ if([string]$k.GetValue($x.Name) -eq $x.New){ if($null -eq $x.Old){ $k.DeleteValue($x.Name) } else { $k.SetValue($x.Name,$x.Old,'String') } }; $k.Close() } }; L "profiles restored: $($o.Count)" } }
function AllBack { ProfilesBack; Set-ItemProperty $r ScfgBinaryPath $v5; Back $isp; Back $dll; Back $drv }
L "start $Mode $Variant $(whoami)"
try {
  State 'before'
  if($Mode -in 'install','rollback'){
    if(Get-Process WindowsCamera -EA 0){ throw 'Camera app is open' }
    if((Get-ItemProperty $r).ScfgBinaryPath -notin (@($v5)+$v64)){ throw 'unexpected ScfgBinaryPath' }
    if(-not (Test-Path $v5) -or -not (Test-Path "$m\com.qti.sensormodule.m52_s5kgw3v5.bin")){ throw 'sensor file v5 missing (rollback target)' }
  }
  if($Mode -eq 'probe'){
    $s="$d\m52fuse.sys"
    if((Sum256 $s) -ne $files['m52fuse.sys']){ throw 'hash m52fuse.sys' }
    if(Get-Service m52fuse -EA 0){ throw 'service m52fuse exists' }
    sc.exe create m52fuse type= kernel start= demand binPath= "\??\$s" | Out-Null; if($LASTEXITCODE){ throw "create rc $LASTEXITCODE" }
    try {
      sc.exe start m52fuse | Out-Null; $rc=$LASTEXITCODE; $q=Get-ItemProperty HKLM:\SYSTEM\CurrentControlSet\Services\m52fuse\Parameters -EA 0
      if($rc -or $q.Done -ne 1){ throw "start rc $rc" }
      $t='binning allowed'; if($q.CamFuse -band 0x80){ $t='binning forbidden' }
      L ("camera feature bits {0:X3}: {1}" -f $q.CamFuse,$t); Set-Content $fuse $t
    } finally { sc.exe stop m52fuse | Out-Null; sc.exe delete m52fuse | Out-Null }
  } elseif($Mode -eq 'install'){
    if(-not (Test-Path $fuse) -or (Get-Content $fuse) -ne 'binning allowed'){ throw 'run -Mode probe first; install needs "binning allowed"' }
    foreach($k in $files.Keys){ if((Sum256 "$d\$k") -ne $files[$k]){ throw "hash $k" } }
    if((Get-PSDrive C).Free -lt 2GB){ throw 'less than 2 GB free' }
    foreach($k in $files.Keys | Where-Object {$_ -like '*.bin'}){ if(-not (Test-Path "$m\$k")){ Copy-Item "$d\$k" $m }; if((Sum256 "$m\$k") -ne $files[$k]){ throw "$m\$k differs" } }
    if(-not (Test-Path $raw)){ New-Item -ItemType Directory $raw | Out-Null }
    icacls $raw /grant '*S-1-1-0:(OI)(CI)M' | Out-Null; if($LASTEXITCODE){ throw 'icacls' }
    try { Swap $isp $isp.New $isp.Src 'pre64'; Swap $dll $dll.New $dll.Src 'pre64'; Swap $drv $drv.New $drv.Src 'pre64'; ProfilesOn; Set-ItemProperty $r ScfgBinaryPath "$m\SCFG_REAR_M52_S5KGW3_64V$Variant.bin" }
    catch { $e=$_.Exception.Message; AllBack; throw "$e (everything put back)" }
  } elseif($Mode -eq 'rollback'){ AllBack }
  if($Mode -ne 'state'){ State 'after' }
  if($Mode -in 'install','rollback'){ L 'reboot needed' }
} catch { L ("ERR "+$_.Exception.Message) }
L 'end'
