# macro3.ps1 = macro2.ps1 for install image v5: library v18, driver and files are already installed, so there is no install and no rollback mode.
# Runs as SYSTEM (camera3.ps1 starts it). Third camera slot \_SB.CAMI: ultrawide IMX258 <-> macro GC5035 (they share the slot, only one works at a time).
#   -Mode macro : slot -> GC5035. REBOOT after it      -Mode wide : slot -> IMX258 again. REBOOT after it      -Mode state : only reads
# Log: C:\m52phone\cam\macro.log
param([ValidateSet('macro','wide','state')][string]$Mode='state')
$ErrorActionPreference='Stop'
$c='C:\m52phone\cam'; $m="$c\m52"; $log="$c\macro.log"; $psave="$c\macro-profiles.json"
function L($t){ "$(Get-Date -f HH:mm:ss) $t" | Out-File $log -Append }
$files=@{
 'files\com.qti.sensormodule.m52_gc5035v1.bin'='D17F5E14BD16CC35825BE41E97F1C8CEA72922FC2CDE354C00FC633A33179AF1'
 'files\CAMI_RES_M52_GC5035.bin'='32210C50D7B339A1847462822BB353714C3FF545D6F5145FB23BD2E2601F786F'
 'files\SCFG_AUX_M52_GC5035.bin'='0038C751EF909A70FF7BB719B1D8B098CCD1F7FB7D08E5168F0006EBC9108C12'
 'files\CAMP_PCFG_M52_FLASH_MACRO.bin'='C061706A3847FE501A685116E1D8C85E473F2F8AE2BC4C9B980AD13E81A1A3EE'
}
$newDll='77A0BEF0F5507DC5C119A6125B15B06A69F94D85C4BEB1C5B957DD86E5D4639E'
$aux='ACPI\QCOM0A99\1C'; $enum='HKLM:\SYSTEM\CurrentControlSet\Enum'
$slot="$enum\$aux\Device Parameters\Resources"; $plat="$enum\ACPI\QCOM0A32\1b\Device Parameters\Resources"
$pw='HKLM:\SYSTEM\CurrentControlSet\Services\m52s2mpb03\Parameters'
$wide=@{Res="$m\CAMI_RES_M52_IMX258.bin";Scfg="$m\SCFG_REAR_M52_IMX258.bin";Pcfg="$m\CAMP_PCFG_M52_FLASH.bin"}
$macro=@{Res="$m\CAMI_RES_M52_GC5035.bin";Scfg="$m\SCFG_AUX_M52_GC5035.bin";Pcfg="$m\CAMP_PCFG_M52_FLASH_MACRO.bin"}
$hk=[Microsoft.Win32.Registry]::LocalMachine
function Sum256($f){ (Get-FileHash -LiteralPath $f).Hash }
$avs=(Get-ItemProperty HKLM:\SYSTEM\CurrentControlSet\Services\qccamavs).ImagePath -replace '^\\SystemRoot',$env:SystemRoot
$dll=Join-Path (Split-Path $avs) 'QcDeviceMFT7280.dll'
function State($w){
  foreach($p in Get-PnpDevice -PresentOnly | ? {$_.InstanceId -match 'QCOM0A(26|06|99|32)|M52S2B03|AVSTREAM'}){ L "$w $($p.InstanceId) $($p.Status) $($p.Problem)" }
  $s=Get-ItemProperty $slot; $q=Get-ItemProperty $pw
  L "$w res=$(Split-Path $s.BinaryPath -Leaf) scfg=$(Split-Path $s.ScfgBinaryPath -Leaf) pcfg=$(Split-Path (Get-ItemProperty $plat).PcfgBinaryPath -Leaf) dll=$((Sum256 $dll).Substring(0,8))"
  L "$w s2mp version=$('{0:X}' -f $q.Version) power=$($q.PowerOn) main=$($q.MainOn) front=$($q.FrontOn) macroWanted=$($q.CamPowerMacro) macroOn=$($q.MacroOn) macroStatus=$($q.MacroStatus) regs=$(($q.RegsAfter | % { '{0:X2}' -f $_ }) -join ' ')"
}
function ProfileKeys { foreach($k in '{e5323777-f976-4f5b-9b55-b94699c46e44}','{65e8773d-8f56-11d0-a3b9-00a0c9223196}','{6994ad05-93ef-11d0-a3cc-00a0c9223196}'){
  $b="SYSTEM\CurrentControlSet\Control\DeviceClasses\$k"; foreach($n in $hk.OpenSubKey($b).GetSubKeyNames()){ if($n -like '*QCOM_AVStream_7280*'){ $x="$b\$n\#{193F2ACD-143D-4440-A3C4-0A2B8E5539E0}\Device Parameters\Profiles"; if($hk.OpenSubKey($x)){ $x } } } } }
# sizes above 5 MP get 8000x6000, which the driver does not offer (macro.ps1 used 6652x4928 here, but the driver does offer that one)
function HideBig {
  $o=@(foreach($p in ProfileKeys){ foreach($q in $hk.OpenSubKey($p).GetSubKeyNames()){ $k=$hk.OpenSubKey("$p\$q"); foreach($n in $k.GetValueNames()){ $v=[string]$k.GetValue($n)
    if($v -match '^Pin[12]:' -and $v -match 'RES==(\d+), *(\d+);' -and [int]$Matches[1] -gt 2592 -and [int]$Matches[1] -lt 8000){ [pscustomobject]@{Path="$p\$q";Name=$n;Value=$v} } }; $k.Close() } })
  L "profiles to hide: $($o.Count)"; if(-not $o.Count){ if(Test-Path $psave){ return }; throw 'profiles of the third camera not found' }
  if(-not (Test-Path $psave)){ ConvertTo-Json @($o) | Set-Content $psave -Encoding UTF8 }
  foreach($x in $o){ $k=$hk.OpenSubKey($x.Path,$true); $k.SetValue($x.Name,($x.Value -replace 'RES==\d+, *\d+;','RES==8000, 6000;'),'String'); $k.Close() }
}
function ShowBig { if(Test-Path $psave){ $o=@(Get-Content $psave -Raw | ConvertFrom-Json | % {$_}); foreach($x in $o){ $k=$hk.OpenSubKey($x.Path,$true); if($k){ $k.SetValue($x.Name,$x.Value,'String'); $k.Close() } }; L "profiles restored: $($o.Count)" } }
function Paths($t,$on){ foreach($f in $t.Values){ if(-not (Test-Path $f)){ throw "no $f" } }
  Set-ItemProperty $slot BinaryPath $t.Res; Set-ItemProperty $slot ScfgBinaryPath $t.Scfg; Set-ItemProperty $plat PcfgBinaryPath $t.Pcfg; Set-ItemProperty $pw CamPowerMacro $on -Type DWord }
L "start $Mode $(whoami)"
try {
  State 'before'
  if($Mode -ne 'state'){
    if(Get-Process WindowsCamera -EA 0){ throw 'Camera app is open' }
    if((Get-ItemProperty $plat).PcfgBinaryPath -notin $wide.Pcfg,$macro.Pcfg){ throw 'unexpected slot map' }
    if((Get-ItemProperty $slot).BinaryPath -notin $wide.Res,$macro.Res -or (Get-ItemProperty $slot).ScfgBinaryPath -notin $wide.Scfg,$macro.Scfg){ throw 'unexpected slot files' }
  }
  if($Mode -eq 'macro'){
    if((Sum256 $dll) -ne $newDll){ throw 'unexpected camera library' }
    if((Get-ItemProperty $pw).Version -ne 0x104){ throw 'm52s2mpb03 1.4 is not running' }
    foreach($k in $files.Keys | ? {$_ -like 'files\*.bin'}){ if((Sum256 "$m\$(Split-Path $k -Leaf)") -ne $files[$k]){ throw "hash $k" } }
    HideBig
    try { Paths $macro 1 } catch { Paths $wide 0; ShowBig; throw }
  } elseif($Mode -eq 'wide'){
    Paths $wide 0; ShowBig
  }
  if($Mode -ne 'state'){ State 'after'; L 'reboot needed' }
} catch { L ("ERR "+$_.Exception.Message) }
L 'end'
