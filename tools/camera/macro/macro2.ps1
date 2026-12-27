# macro2.ps1 = macro.ps1 with the photo size list fixed.
# SYSTEM one-shot task. Third camera slot \_SB.CAMI: ultrawide IMX258 <-> macro GC5035 (they share the slot, only one works at a time).
#   -Mode install : once. Copies the files, installs m52s2mpb03 1.4, replaces QcDeviceMFT7280.dll (d7723e5d) by the copy with the GC5035 library.
#                   The third slot stays ultrawide. The old DLL is kept next to it as .pre-gc5035
#   -Mode macro   : slot -> GC5035 (resource file, sensor file, slot map, LDO4, photo sizes above 5 MP hidden). REBOOT after it
#   -Mode wide    : slot -> IMX258 again. REBOOT after it
#   -Mode rollback: wide + the old DLL. Driver 1.4 stays: with CamPowerMacro = 0 it does the same as 1.3. REBOOT after it
#   -Mode state   : only reads
# Log: C:\m52phone\cam\macro.log
param([ValidateSet('install','macro','wide','rollback','state')][string]$Mode='state')
$ErrorActionPreference='Stop'
$c='C:\m52phone\cam'; $d="$c\macro"; $m="$c\m52"; $log="$c\macro.log"; $psave="$c\macro-profiles.json"
function L($t){ "$(Get-Date -f HH:mm:ss) $t" | Out-File $log -Append }
$files=@{
 'files\com.qti.sensormodule.m52_gc5035v1.bin'='D17F5E14BD16CC35825BE41E97F1C8CEA72922FC2CDE354C00FC633A33179AF1'
 'files\CAMI_RES_M52_GC5035.bin'='32210C50D7B339A1847462822BB353714C3FF545D6F5145FB23BD2E2601F786F'
 'files\SCFG_AUX_M52_GC5035.bin'='0038C751EF909A70FF7BB719B1D8B098CCD1F7FB7D08E5168F0006EBC9108C12'
 'files\CAMP_PCFG_M52_FLASH_MACRO.bin'='C061706A3847FE501A685116E1D8C85E473F2F8AE2BC4C9B980AD13E81A1A3EE'
 'files\QcDeviceMFT7280-gc5035.dll'='5F1F011F6FB05FE1863F68DB6A71C5CCE176B17F6C84EC75EB0BA1164821BA2D'
 's2mp-1.4\m52s2mpb03.sys'='C97119F7B99C70C1386C28BB9BE507EEB7E6DD5D6BD17773716C6FB513C196DC'
 's2mp-1.4\m52s2mpb03.inf'='88AEA9C1C222299805B4F20DB161B974A03BE8EE6E3D85B335DE4D558C80E878'
 's2mp-1.4\m52s2mpb03.cat'='DC36C8EA71C734D51E916D8983EA79CACFB9E0A81ADA639CE9406285EE02410A'
}
$oldDll='D7723E5DCACE7ACFCE2ABD72BDE487C4BCC5C153D0730B5957E173FB4FCBA4BE'; $newDll=$files['files\QcDeviceMFT7280-gc5035.dll']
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
function SwapDll($from,$to,$src,$keep){
  $h=Sum256 $dll; if($h -eq $to){ L 'dll already'; return }; if($h -ne $from){ throw "unexpected dll $h" }; if((Sum256 $src) -ne $to){ throw "source $src" }
  $k="$dll.$keep"; if(Test-Path $k){ $k="$k.$(Get-Date -f HHmmss)" }; Rename-Item $dll (Split-Path $k -Leaf)
  try { Copy-Item $src $dll; if((Sum256 $dll) -ne $to){ throw 'copy dll' } }
  catch { if(Test-Path $dll){ Rename-Item $dll "$(Split-Path $dll -Leaf).bad$(Get-Date -f HHmmss)" }; Rename-Item $k (Split-Path $dll -Leaf); throw } }
L "start $Mode $(whoami)"
try {
  State 'before'
  if($Mode -ne 'state'){
    if(Get-Process WindowsCamera -EA 0){ throw 'Camera app is open' }
    if((Get-ItemProperty $plat).PcfgBinaryPath -notin $wide.Pcfg,$macro.Pcfg){ throw 'unexpected slot map' }
    if((Get-ItemProperty $slot).BinaryPath -notin $wide.Res,$macro.Res -or (Get-ItemProperty $slot).ScfgBinaryPath -notin $wide.Scfg,$macro.Scfg){ throw 'unexpected slot files' }
  }
  if($Mode -eq 'install'){
    foreach($k in $files.Keys){ if((Sum256 "$d\$k") -ne $files[$k]){ throw "hash $k" } }
    if((Sum256 $dll) -notin $oldDll,$newDll){ throw 'unexpected dll' }
    foreach($k in $files.Keys | ? {$_ -like 'files\*.bin'}){ $t="$m\$(Split-Path $k -Leaf)"; if(-not (Test-Path $t)){ Copy-Item "$d\$k" $t }; if((Sum256 $t) -ne $files[$k]){ throw "$t differs" } }
    Set-ItemProperty $pw CamPowerMacro 0 -Type DWord
    $q=pnputil /add-driver "$d\s2mp-1.4\m52s2mpb03.inf" /install; $rc=$LASTEXITCODE; L "pnputil rc $rc"; if($rc -notin 0,259,3010){ $q | ? {$_} | % { L "  $_" }; throw 'pnputil' }
    Start-Sleep 3; if((Get-ItemProperty $pw).Version -ne 0x104){ L 'driver 1.4 starts after the reboot' }
    SwapDll $oldDll $newDll "$d\files\QcDeviceMFT7280-gc5035.dll" 'pre-gc5035'
  } elseif($Mode -eq 'macro'){
    if((Sum256 $dll) -ne $newDll){ throw 'run -Mode install first' }
    if((Get-ItemProperty $pw).Version -ne 0x104){ throw 'm52s2mpb03 1.4 is not running' }
    foreach($k in $files.Keys | ? {$_ -like 'files\*.bin'}){ if((Sum256 "$m\$(Split-Path $k -Leaf)") -ne $files[$k]){ throw "hash $k" } }
    HideBig
    try { Paths $macro 1 } catch { Paths $wide 0; ShowBig; throw }
  } elseif($Mode -in 'wide','rollback'){
    Paths $wide 0; ShowBig
    if($Mode -eq 'rollback'){ $k=Get-ChildItem "$dll.pre-gc5035*" | ? {(Sum256 $_.FullName) -eq $oldDll} | Select-Object -First 1; if((Sum256 $dll) -ne $oldDll){ if(-not $k){ throw 'old dll not found' }; SwapDll $newDll $oldDll $k.FullName 'gc5035' } }
  }
  if($Mode -ne 'state'){ State 'after'; L 'reboot needed' }
} catch { L ("ERR "+$_.Exception.Message) }
L 'end'
