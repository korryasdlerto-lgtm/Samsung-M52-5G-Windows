# SYSTEM one-shot task. Rear slot CAMS: S5KGW3 (main 64 MP) instead of IMX258 (ultra-wide). The front camera IMX616 is not touched.
#   -Mode install : hashes, m52s2mpb03 1.3 + CamPowerMain=1, module/RES/SCFG/PCFG paths, QcDeviceMFT7280.dll d7723e5d -> c19fc549
#   -Mode rollback: IMX258 back (paths, CamPowerMain=0, DLL). Driver 1.3 stays: without CamPowerMain it behaves like 1.2
# Both work after a reboot. Log: C:\m52phone\cam\main.log
param([ValidateSet('install','rollback')][string]$Mode='install')
$ErrorActionPreference='Stop'
$log='C:\m52phone\cam\main.log'; function L($t){ "$(Get-Date -f HH:mm:ss) $t" | Out-File $log -Append }
$d='C:\m52phone\cam\main'; $m='C:\m52phone\cam\m52'
$files=[ordered]@{
 "$d\com.qti.sensormodule.m52_s5kgw3v1.bin"='D224A8B49A1728C67D34ED71A585BAC8556DD40525BCDD45B6851DDDA0D62BA6'
 "$d\CAMS_RES_M52_S5KGW3.bin"='8DC7216BC8B66CC8009FEE0BF610BEFA0FD759CEE004FF42A183A743166485E4'
 "$d\SCFG_REAR_M52_S5KGW3.bin"='6335E60A78FB9D54D40ED35CB24DF30B770ACD862C896EA0484303D3EC9A7839'
 "$d\CAMP_PCFG_M52_MAIN.bin"='FE95E99481B7F77EA784C671D2F3AE9434DB8EBC126E858ABC8452CF9DB84B92'
 "$d\QcDeviceMFT7280-gw3.dll"='C19FC54936ADB05779A0946B3FA3A78CF5C599D1BF56BE0637EB9C2D7DFABB98'
 "$d\s2mp-1.3\m52s2mpb03.sys"='08E0C815AF57BDDF8561C2AD4FEC38EF0F3FCBA1AD820C03D8753FDDE5D93D6A'
 "$d\s2mp-1.3\m52s2mpb03.inf"='64DDCE36D0971B5924FE95D22739602700A69C6CD650776109FBFD937648315D'
 "$d\s2mp-1.3\m52s2mpb03.cat"='D2619ED69AFB96C5FF725AEBB7B49ECA4D78A6EB6AEC6D692704B3B9B44AAB04'
}
$dllOld='D7723E5DCACE7ACFCE2ABD72BDE487C4BCC5C153D0730B5957E173FB4FCBA4BE'; $dllNew=$files["$d\QcDeviceMFT7280-gw3.dll"]
$enum='HKLM:\SYSTEM\CurrentControlSet\Enum'; $par='HKLM:\SYSTEM\CurrentControlSet\Services\m52s2mpb03\Parameters'
function Set-Cam($res,$scfg,$pcfg){
  Set-ItemProperty $cams BinaryPath "$m\$res"; Set-ItemProperty $cams ScfgBinaryPath "$m\$scfg"; Set-ItemProperty $camp PcfgBinaryPath "$m\$pcfg"
}
function Swap-Dll($from,$to,$src,$keep){
  $h=(Get-FileHash $dll).Hash
  if($h -eq $to){ L 'dll: already'; return }; if($h -ne $from){ throw "dll: unexpected $h" }
  if((Get-FileHash $src).Hash -ne $to){ throw "dll source $src" }
  $k="$dll.$keep"; if(Test-Path $k){ if((Get-FileHash $k).Hash -ne $from){ throw "$k differs" }; $k="$k.$(Get-Date -f HHmmss)" }
  Rename-Item $dll (Split-Path $k -Leaf)
  try { Copy-Item $src $dll; if((Get-FileHash $dll).Hash -ne $to){ throw 'dll copy' } }
  catch { if(Test-Path $dll){ Rename-Item $dll "$(Split-Path $dll -Leaf).bad$(Get-Date -f HHmmss)" }; Rename-Item $k (Split-Path $dll -Leaf); throw }
  L "dll: $((Get-FileHash $dll).Hash.Substring(0,8))"
}
function State($w){ $p=Get-ItemProperty $par; L "$w res=$((Get-ItemProperty $cams).BinaryPath) scfg=$((Get-ItemProperty $cams).ScfgBinaryPath) pcfg=$((Get-ItemProperty $camp).PcfgBinaryPath) CamPowerMain=$($p.CamPowerMain) ver=$('{0:x}' -f $p.Version) MainStatus=$('{0:x}' -f $p.MainStatus) MainOn=$($p.MainOn) PowerStatus=$('{0:x}' -f $p.PowerStatus) FrontOn=$($p.FrontOn)" }
L "start $Mode $(whoami)"
try {
  $c=@(Get-PnpDevice -PresentOnly | ? {$_.InstanceId -like 'ACPI\QCOM0A26\*'}); if($c.Count -ne 1){ throw "CAMS devices: $($c.Count)" }
  $cams="$enum\$($c[0].InstanceId)\Device Parameters\Resources"; $camp="$enum\ACPI\QCOM0A32\1b\Device Parameters\Resources"
  $avs=(Get-ItemProperty HKLM:\SYSTEM\CurrentControlSet\Services\qccamavs).ImagePath -replace '^\\SystemRoot',$env:SystemRoot
  $dll=Join-Path (Split-Path $avs) 'QcDeviceMFT7280.dll'; if(-not (Test-Path $dll)){ throw "no $dll" }
  State 'before'
  if($Mode -eq 'install'){
    foreach($k in $files.Keys){ if((Get-FileHash $k).Hash -ne $files[$k]){ throw "hash $k" } }
    foreach($n in 'CAMS_RES_M52_IMX258.bin','SCFG_REAR_M52_IMX258.bin','CAMP_PCFG_M52_DUAL.bin'){ if(-not (Test-Path "$m\$n")){ throw "no $n for rollback" } }
    foreach($n in 'com.qti.sensormodule.m52_s5kgw3v1.bin','CAMS_RES_M52_S5KGW3.bin','SCFG_REAR_M52_S5KGW3.bin','CAMP_PCFG_M52_MAIN.bin'){
      if(Test-Path "$m\$n"){ if((Get-FileHash "$m\$n").Hash -ne $files["$d\$n"]){ throw "$m\$n differs" } } else { Copy-Item "$d\$n" $m } }
    $o=pnputil /add-driver "$d\s2mp-1.3\m52s2mpb03.inf" /install; $rc=$LASTEXITCODE; L "pnputil rc $rc"; $o | ? {$_} | % { L "  $_" }
    if($rc -notin 0,259,3010){ throw 'pnputil' }
    try { Swap-Dll $dllOld $dllNew "$d\QcDeviceMFT7280-gw3.dll" 'nolossy'
      Set-ItemProperty $par CamPowerMain 1 -Type DWord
      Set-Cam 'CAMS_RES_M52_S5KGW3.bin' 'SCFG_REAR_M52_S5KGW3.bin' 'CAMP_PCFG_M52_MAIN.bin' }
    catch { $e=$_; Set-Cam 'CAMS_RES_M52_IMX258.bin' 'SCFG_REAR_M52_IMX258.bin' 'CAMP_PCFG_M52_DUAL.bin'; Set-ItemProperty $par CamPowerMain 0 -Type DWord; throw $e }
  } else {
    Set-Cam 'CAMS_RES_M52_IMX258.bin' 'SCFG_REAR_M52_IMX258.bin' 'CAMP_PCFG_M52_DUAL.bin'
    Set-ItemProperty $par CamPowerMain 0 -Type DWord
    if((Get-FileHash $dll).Hash -eq $dllNew){ Swap-Dll $dllNew $dllOld 'C:\m52phone\cam\QcDeviceMFT7280-nolossy.dll' 'gw3' }
  }
  State 'after'
} catch { L ("ERR "+$_.Exception.Message) }
L 'end'
