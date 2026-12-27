# SYSTEM one-shot task (needs rights on the Enum keys). Both cameras: slot 0 = IMX258 rear (CAMS), slot 1 = IMX616 front (CAMF, not touched).
#   -Mode install : checks hashes, CAMP_PCFG -> M52_DUAL, then pnputil adds qccamrearsensor7280.inf
#   -Mode rollback: CAMP_PCFG -> M52_IMX616 (front only), removes the rear driver package
# Works after a reboot (nothing is restarted here). Log: C:\m52phone\cam\dual.log
param([ValidateSet('install','rollback')][string]$Mode='install')
$ErrorActionPreference='Stop'
$log='C:\m52phone\cam\dual.log'; function L($t){ "$(Get-Date -f HH:mm:ss) $t" | Out-File $log -Append }
L "start $Mode $(whoami)"
$m='C:\m52phone\cam\m52'; $d='C:\m52phone\cam\rear-drv'
$files=@{
 "$d\qccamrearsensor7280.sys"='66D37363A14C3401D86C425D40FF61C92E5309E699D1822FC2DC8C5C86CD9337'
 "$d\qccamrearsensor7280.inf"='CF9040EDD0D23E0441CBFDE448F6D46045C0281CE35C898A3D72ACBA074767CE'
 "$d\qccamrearsensor7280.cat"='6A5BE08FBC3ACEDECEBAE3125E2368913B249B201FF28DBF89B926B701D00298'
 "$m\CAMS_RES_M52_IMX258.bin"='3523D90552F94EEB2889A0A0E36E8ED32F4519231C7C2E9A083235E6292C216C'
 "$m\SCFG_REAR_M52_IMX258.bin"='C831A3D589F5A802EB1F61C2115669B35E5891C3DC24EAF76F071B04CE240A18'
 "$m\CAMP_PCFG_M52_DUAL.bin"='21B50E1405E228AE0BD19D663627C837799EE6830EFE45DBDE00F7AD0E43C60E'
 "$m\CAMP_PCFG_M52_IMX616.bin"='FE95E99481B7F77EA784C671D2F3AE9434DB8EBC126E858ABC8452CF9DB84B92'
 "$m\com.qti.sensormodule.m52_imx258v5.bin"='7450F418'
}
$camf='HKLM:\SYSTEM\CurrentControlSet\Enum\ACPI\QCOM0A06\1a\Device Parameters\Resources'
$camp='HKLM:\SYSTEM\CurrentControlSet\Enum\ACPI\QCOM0A32\1b\Device Parameters\Resources'
try {
  foreach($k in $files.Keys){ if($Mode -eq 'rollback' -and $k -notlike '*IMX616*'){continue}; if(-not (Get-FileHash $k).Hash.StartsWith($files[$k])){throw "hash $k"} }
  $old=(Get-ItemProperty $camp).PcfgBinaryPath; L "before: Pcfg=$old CAMF=$((Get-ItemProperty $camf).BinaryPath)"
  if($Mode -eq 'install'){
    if((Get-ItemProperty $camf).BinaryPath -ne "$m\CAMF_RES_M52_IMX616.bin"){throw 'the front slot is not IMX616'}
    Set-ItemProperty $camp PcfgBinaryPath "$m\CAMP_PCFG_M52_DUAL.bin"
    pnputil /add-driver "$d\qccamrearsensor7280.inf" /install | Out-Null; $rc=$LASTEXITCODE; L "pnputil rc $rc"
    if($rc -notin 0,3010,259){ Set-ItemProperty $camp PcfgBinaryPath $old; throw 'pnputil failed, Pcfg restored' }
  } else {
    Set-ItemProperty $camp PcfgBinaryPath "$m\CAMP_PCFG_M52_IMX616.bin"
    foreach($x in Get-WindowsDriver -Online | ? {$_.OriginalFileName -like '*\qccamrearsensor7280.inf'}){ pnputil /delete-driver $x.Driver /uninstall | Out-Null; L "removed $($x.Driver) rc $LASTEXITCODE" }
  }
  $p=Get-PnpDevice -PresentOnly | ? {$_.InstanceId -like 'ACPI\QCOM0A26\*'}
  L "after: Pcfg=$((Get-ItemProperty $camp).PcfgBinaryPath) CAMS=$($p.Status) $($p.Problem) $($p.FriendlyName)"
} catch { L ("ERR "+$_.Exception.Message) }
L 'end'
