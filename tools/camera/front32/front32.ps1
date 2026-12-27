# SYSTEM one-shot task. Front camera IMX616: 32 MP photo (list entry 6652x4928, sensor mode 6528x4896) and 4K video (24 fps at most). First trial.
#   -Mode install : checks everything first, then library v15, camera driver v6, ISP driver v2, sensor file v2 of the front camera, photo and video profiles.
#                   The replaced files stay next to the new ones as .pre32. If one step fails, everything is put back
#   -Mode rollback: puts all of it back (library v14, camera driver v5, ISP driver of the 64 MP kit, sensor file v1, profiles)
#   -Mode state   : only reads
# Camera app closed; reboot after install and after rollback. Roll this kit back before any older kit (flashfix5, cam64-v11, macro2).
# If Windows does not start: in TWRP, in the folder of qccamavs7280.sys, rename it away and rename qccamavs7280.sys.pre32 to qccamavs7280.sys;
# the same for qccamisp7280.sys in its folder. Log: C:\m52phone\cam\front32.log
param([ValidateSet('install','rollback','state')][string]$Mode='state')
$ErrorActionPreference='Stop'
$c='C:\m52phone\cam'; $d="$c\front32"; $m="$c\m52"; $log="$c\front32.log"; $psave="$c\front32-profiles-before.json"
function L($t){ "$(Get-Date -f HH:mm:ss) $t" | Out-File $log -Append }
function Sum256($f){ (Get-FileHash -LiteralPath $f).Hash }
$bins=@{
 'com.qti.sensormodule.m52_imx616v2.bin'='9A849B45192E537388496E0774365B029077290C9EF0B688F01AE4C09FC8E2C1'
 'SCFG_FRONT_M52_IMX616_32.bin'='5895805E842400305D13436453F50E18734BA86AFF98D0319635C88341A93D39'
}
$avs=(Get-ItemProperty HKLM:\SYSTEM\CurrentControlSet\Services\qccamavs).ImagePath -replace '^\\SystemRoot',$env:SystemRoot
$swap=@(
 @{Name='library';File=(Join-Path (Split-Path $avs) 'QcDeviceMFT7280.dll');Src="$d\QcDeviceMFT7280-v15.dll";Old='9D88AAC0BF0C971D9B2B25478E8882B96FC67CA86C79DBB9DA5DF49E379902EC';New='9A3FC4218DBF430F0A03DFD6FBA853DFB0C963BD89D9E1254DC391E54E98D32F'}
 @{Name='avstream';File=$avs;Src="$d\qccamavs7280-v6.sys";Old='27EAEFC8E3C988C9CA3D90759CD4FBEDB083190DB2BF2E6A136BDF33152CB768';New='072BE453193C93CCD1C555028E6734CBE11CFD9C84640E0DC6DD3216E3C906D9'}
 @{Name='isp';File='C:\Windows\System32\DriverStore\FileRepository\qccamisp7280.inf_arm64_29dbb9a2db83bc82\qccamisp7280.sys';Src="$d\qccamisp7280-v2.sys";Old='DE96B633970E5F68F1F87E3BEE37D07CE9B238C044FA59C5ED11EDBDEB7189E3';New='51B7EA086F068DC8A59691FA3A4BDBC662228232EFC59DBFB9784E347F8FB957'}
)
$r='HKLM:\SYSTEM\CurrentControlSet\Enum\ACPI\QCOM0A06\1a\Device Parameters\Resources'
$scfgOld="$m\SCFG_FRONT_M52_IMX616.bin"; $scfgNew="$m\SCFG_FRONT_M52_IMX616_32.bin"
$hk=[Microsoft.Win32.Registry]::LocalMachine
$add=@{
 'KSCAMERAPROFILE_BalancedVideoAndPhoto,2000'='Pin1:((RES==6652, 4928;FRT==75,10;SUT==NV12))'
 'KSCAMERAPROFILE_HighQualityPhoto,2000'='Pin1:((RES==6652, 4928;FRT==75,10;SUT==NV12))'
 'KSCAMERAPROFILE_VideoRecording,1000'='Pin2:((RES==3840, 2160;FRT==30,1;SUT==NV12))'
}
function State($w){
  $s=($swap | ForEach-Object { "$($_.Name)=$((Sum256 $_.File).Substring(0,8))" }) -join ' '
  $p=Get-PnpDevice -InstanceId 'ACPI\QCOM0A06\1A'
  L "$w $s scfg=$(Split-Path (Get-ItemProperty $r).ScfgBinaryPath -Leaf) CAMF=$($p.Status) freeMB=$([int]((Get-CimInstance Win32_OperatingSystem).FreePhysicalMemory/1024))"
}
function Keep($x){ "$($x.File).pre32" }
function Put($x){
  $h=Sum256 $x.File; if($h -eq $x.New){ L "$($x.Name) already"; return }
  $k=Keep $x
  if(Test-Path $k){ Rename-Item $k "$(Split-Path $k -Leaf).$(Get-Date -f HHmmss)" }
  Rename-Item $x.File (Split-Path $k -Leaf)
  try { Copy-Item $x.Src $x.File; if((Sum256 $x.File) -ne $x.New){ throw "$($x.Name): copy differs" } }
  catch { if(Test-Path $x.File){ Rename-Item $x.File "$(Split-Path $x.File -Leaf).bad$(Get-Date -f HHmmss)" }; Rename-Item $k (Split-Path $x.File -Leaf); throw }
  L "$($x.Name) -> $($x.New.Substring(0,8))"
}
function Back($x){
  if((Sum256 $x.File) -eq $x.Old){ return }
  $k=Keep $x; if(-not (Test-Path $k) -or (Sum256 $k) -ne $x.Old){ throw "$($x.Name): old file not found" }
  Rename-Item $x.File "$(Split-Path $x.File -Leaf).was32.$(Get-Date -f HHmmss)"; Rename-Item $k (Split-Path $x.File -Leaf); L "$($x.Name) back to $($x.Old.Substring(0,8))"
}
function ProfileKeys { foreach($k in '{e5323777-f976-4f5b-9b55-b94699c46e44}','{65e8773d-8f56-11d0-a3b9-00a0c9223196}','{6994ad05-93ef-11d0-a3cc-00a0c9223196}'){
  $b="SYSTEM\CurrentControlSet\Control\DeviceClasses\$k"; $bk=$hk.OpenSubKey($b); if(-not $bk){ continue }
  foreach($n in $bk.GetSubKeyNames()){ if($n -like '*QCOM_AVStream_7280*'){ $x="$b\$n\#{4FAEAFD4-041B-4E46-85FD-400473891182}\Device Parameters\Profiles"; if($hk.OpenSubKey($x)){ $x } } } } }
function ProfilePlan { foreach($p in ProfileKeys){ foreach($q in $add.Keys){
  $k=$hk.OpenSubKey("$p\$q"); if(-not $k){ throw "no profile $q" }
  $names=@($k.GetValueNames() | Where-Object {$_ -match '^MTF\d+$'}); $vals=@($names | ForEach-Object {[string]$k.GetValue($_)}); $k.Close()
  if($vals -contains $add[$q]){ continue }
  $i=0; while($names -contains "MTF$i"){ $i++ }; if($i -ne $names.Count){ throw "profile $q has a gap" }
  [pscustomobject]@{Path="$p\$q";Name="MTF$i";New=$add[$q]} } } }
function ProfilesOn($o){
  if(-not $o.Count){ L 'profiles already'; return }
  ConvertTo-Json @($o) | Set-Content $psave -Encoding UTF8
  foreach($x in $o){ $k=$hk.OpenSubKey($x.Path,$true); $k.SetValue($x.Name,$x.New,'String'); $k.Close() }; L "profiles added: $($o.Count)"
}
function ProfilesBack { if(Test-Path $psave){ $o=@(Get-Content $psave -Raw | ConvertFrom-Json | ForEach-Object {$_})
  foreach($x in $o){ $k=$hk.OpenSubKey($x.Path,$true); if($k){ if([string]$k.GetValue($x.Name) -eq $x.New){ $k.DeleteValue($x.Name) }; $k.Close() } }
  Rename-Item $psave "front32-profiles-before.$(Get-Date -f HHmmss).json"; L "profiles removed: $($o.Count)" } }
function AllBack { ProfilesBack; Set-ItemProperty $r ScfgBinaryPath $scfgOld; foreach($x in $swap){ Back $x } }
L "start $Mode $(whoami)"
try {
  State 'before'
  if($Mode -ne 'state'){
    if(Get-Process WindowsCamera -EA 0){ throw 'Camera app is open' }
    if((Get-ItemProperty $r).ScfgBinaryPath -notin $scfgOld,$scfgNew){ throw 'unexpected ScfgBinaryPath' }
    if(-not (Test-Path $scfgOld) -or -not (Test-Path "$m\com.qti.sensormodule.m52_imx616v1.bin")){ throw 'sensor file v1 missing (rollback target)' }
    foreach($x in $swap){ $h=Sum256 $x.File; if($h -notin $x.Old,$x.New){ throw "$($x.Name): unexpected file $($h.Substring(0,8))" } }
  }
  if($Mode -eq 'install'){
    foreach($k in $bins.Keys){ if((Sum256 "$d\$k") -ne $bins[$k]){ throw "hash $k" } }
    foreach($x in $swap){ if((Sum256 $x.Src) -ne $x.New){ throw "hash $($x.Src)" } }
    if((Get-PSDrive C).Free -lt 1GB){ throw 'less than 1 GB free' }
    $plan=@(ProfilePlan); if(-not $plan.Count -and -not (Test-Path $psave)){ throw 'front profiles not found' }
    foreach($k in $bins.Keys){ if(-not (Test-Path "$m\$k")){ Copy-Item "$d\$k" $m }; if((Sum256 "$m\$k") -ne $bins[$k]){ throw "$m\$k differs" } }
    try { foreach($x in $swap){ Put $x }; ProfilesOn $plan; Set-ItemProperty $r ScfgBinaryPath $scfgNew }
    catch { $e=$_.Exception.Message; AllBack; throw "$e (everything put back)" }
  } elseif($Mode -eq 'rollback'){ AllBack }
  if($Mode -ne 'state'){ State 'after'; L 'reboot needed' }
} catch { L "ERR $($_.Exception.Message)" }
L 'end'
