# SYSTEM one-shot task. Switches the CAMF slot from IMX258 (rear ultrawide) to IMX616 (front) and back.
#   -Mode install : checks ALL hashes first, then CSI driver (original -> .orig), CAMF/CAMP registry paths, CamPowerFront=1
#   -Mode rollback: IMX258 paths, CamPowerFront=0, original CSI driver
# Needs m52s2mpb03 1.2 installed before (pnputil). Nothing is restarted here; works after a reboot. Log: C:\m52phone\cam\front616.log
param([ValidateSet('install','rollback')][string]$Mode='install')
$ErrorActionPreference='Stop'
$log='C:\m52phone\cam\front616.log'; function L($t){ "$(Get-Date -f HH:mm:ss) $t" | Out-File $log -Append }
L "start $Mode $(whoami)"
$m='C:\m52phone\cam\m52'
$src='C:\m52phone\cam\qccammipicsi7280-phy4.sys'
$old='4416E887A6453C250C77BCFC917C3966B0BF4B9CB582F64A899BF462523FE702'
$new='4946B05F38366679E46B36C17DDD332EC48651F2682C53D0FFFF0141AB7B936C'
$files=@{
 'CAMF_RES_M52_IMX616.bin'='0F87A6C7571196E51A0FF9B236C28499F46E9888EB704A0326E0B29A28B9166B'
 'CAMP_PCFG_M52_IMX616.bin'='FE95E99481B7F77EA784C671D2F3AE9434DB8EBC126E858ABC8452CF9DB84B92'
 'SCFG_FRONT_M52_IMX616.bin'='F2327F8CCAB95985256F59F174D6D97FC6ABAD3032F3170159817F103C6B1176'
 'com.qti.sensormodule.m52_imx616v1.bin'='A23BB3002932109FD085A680C6F21E8B6DE98D4823305E4CAE88DD343714AC22'
 'CAMF_RES_M52_IMX258.bin'='B5D449FF6B31B43E3D35A5A3FED78353FB7E0B1D6F925FBE161A5A13C751BECB'
 'SCFG_FRONT_M52_IMX258_v5.bin'='C831A3D589F5A802EB1F61C2115669B35E5891C3DC24EAF76F071B04CE240A18'
 'CAMP_PCFG_M52.bin'='AAD6A458DF223087D93BA7F4050C9BDD70A512D03F23A3CE92B00C1D5F543878'
}
$camf='HKLM:\SYSTEM\CurrentControlSet\Enum\ACPI\QCOM0A06\1a\Device Parameters\Resources'
$camp='HKLM:\SYSTEM\CurrentControlSet\Enum\ACPI\QCOM0A32\1b\Device Parameters\Resources'
$s2='HKLM:\SYSTEM\CurrentControlSet\Services\m52s2mpb03'
function SetPaths($res,$scfg,$pcfg,$front){
  Set-ItemProperty $camf BinaryPath "$m\$res"; Set-ItemProperty $camf ScfgBinaryPath "$m\$scfg"; Set-ItemProperty $camp PcfgBinaryPath "$m\$pcfg"
  New-ItemProperty "$s2\Parameters" CamPowerFront -PropertyType DWord -Value $front -Force | Out-Null
}
try {
  # --- checks, nothing is changed before they all pass
  foreach($k in $files.Keys){ if($Mode -eq 'rollback' -and $k -like '*616*'){continue}; if((Get-FileHash "$m\$k").Hash -ne $files[$k]){throw "hash $k"} }
  foreach($p in $camf,$camp,"$s2\Parameters"){ if(-not (Test-Path $p)){throw "no key $p"} }
  if((Get-ItemProperty "$s2\Parameters").CamPower -ne 1){throw 'CamPower is not 1'}
  $d=@(Get-ChildItem 'C:\Windows\System32\DriverStore\FileRepository' -Directory -Filter 'qccammipicsi7280.inf_arm64_*')
  if($d.Count -ne 1){throw "CSI DriverStore folders: $($d.Count)"}
  $f="$($d[0].FullName)\qccammipicsi7280.sys"; $o="$f.orig"; $h=(Get-FileHash $f).Hash
  L "before: BinaryPath=$((Get-ItemProperty $camf).BinaryPath) Scfg=$((Get-ItemProperty $camf).ScfgBinaryPath) Pcfg=$((Get-ItemProperty $camp).PcfgBinaryPath) csi=$($h.Substring(0,8))"
  if($Mode -eq 'install'){
    if((Get-FileHash $src).Hash -ne $new){throw 'CSI source hash'}
    if($h -ne $new){
      if($h -ne $old){throw "CSI installed file unexpected $h"}
      if(Test-Path $o){ if((Get-FileHash $o).Hash -ne $old){throw '.orig hash'}; Rename-Item $f ("qccammipicsi7280.sys.was-"+(Get-Date -f HHmmss)) }
      else { Rename-Item $f 'qccammipicsi7280.sys.orig' }
      try { Copy-Item $src $f } catch { if(-not (Test-Path $f)){Copy-Item $o $f}; throw }
    }
    SetPaths 'CAMF_RES_M52_IMX616.bin' 'SCFG_FRONT_M52_IMX616.bin' 'CAMP_PCFG_M52_IMX616.bin' 1
  } else {
    SetPaths 'CAMF_RES_M52_IMX258.bin' 'SCFG_FRONT_M52_IMX258_v5.bin' 'CAMP_PCFG_M52.bin' 0
    if($h -ne $old){ if((Get-FileHash $o).Hash -ne $old){throw '.orig hash'}; Rename-Item $f ("qccammipicsi7280.sys.phy4-"+(Get-Date -f HHmmss)); Copy-Item $o $f }
  }
  L "after: BinaryPath=$((Get-ItemProperty $camf).BinaryPath) Scfg=$((Get-ItemProperty $camf).ScfgBinaryPath) Pcfg=$((Get-ItemProperty $camp).PcfgBinaryPath) csi=$((Get-FileHash $f).Hash.Substring(0,8)) sig=$((Get-AuthenticodeSignature $f).Status) front=$((Get-ItemProperty "$s2\Parameters").CamPowerFront)"
} catch { L ("ERR "+$_.Exception.Message) }
L 'end'
