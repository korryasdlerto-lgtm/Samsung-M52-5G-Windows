# SYSTEM one-shot task. Third camera: IMX258 ultrawide in the slot \_SB.CAMI next to S5KGW3 (rear) and IMX616 (front).
#   -Mode slot    : step 1. Files, slot driver (QCOM0A99), platform slot map TRIPLE. Reboot after it. The Camera app does not show the camera yet
#   -Mode avs     : step 2, only if step 1 works. Interfaces (extension INF), the patched qccamavs7280.sys (third camera + 3264x2448 photo of the front camera),
#                   and the photo profiles of the front camera: 2592x1944 -> 3264x2448. The originals are kept. Reboot after it
#   -Mode rollback: undoes both steps: original qccamavs7280.sys, the map that was set before, removes the two INF packages. Reboot after it
#   -Mode state   : only reads
# If Windows does not start after step 2: in TWRP, in the folder of $sysf, rename qccamavs7280.sys away and qccamavs7280.sys.orig to qccamavs7280.sys.
# Log: C:\m52phone\cam\aux3.log. Version b of aux3.ps1
param([ValidateSet('slot','avs','rollback','state')][string]$Mode='state')
$ErrorActionPreference='Stop'
$c='C:\m52phone\cam'; $d="$c\aux3"; $m="$c\m52"; $save="$c\aux3-before.json"; $log="$c\aux3.log"
function L($t){ "$(Get-Date -f HH:mm:ss) $t" | Out-File $log -Append }
$files=@{
 'slot-drv\qccamauxsensor7280.sys'='2D4649F29203F9FCD688AD228EA7DF371D2773573ACC5E7CF48DD9C4F962225C'
 'slot-drv\qccamauxsensor7280.inf'='577954A3B26369B7A085C342734B1B941966A22FC6BA64AD45A4615EAB9FD495'
 'slot-drv\qccamauxsensor7280.cat'='94F28640AFFC19DFC7EF870CA9C84841F461DD23D63CE38DDD7A6F64E35A6CF0'
 'avs-ext\m52avsaux.inf'='2BB9E5F16F03A660FC65EDDE1A0E9353DCFFB46B0F374DE1050BCDA959427FC4'
 'avs-ext\m52avsaux.cat'='016153F5A2F5B8F3B0AC49ABE480E8829DCB31AF03504C8EA78C42779459F2DA'
 'files\CAMI_RES_M52_IMX258.bin'='0D83C45B75C6AEF99F700EB6AE55D9852EC1C4697D16A58401C44DECC32CEA60'
 'files\CAMP_PCFG_M52_TRIPLE.bin'='DD47C3F3C6BAF858CA57B1F1B73FDEBB8BC80FD981CAAD523D542ED243209125'
 'avs\qccamavs7280-aux-front8.sys'='BB5C610AA4A33D2354C7C15E566AEEF035457CB36490CEB3CDB80AD3FA1E2D76'
}
$orig='D8B99364FF835BC0D8D097DF806222A37005FBEB2E5FA12292A36D49F03B8187'; $new=$files['avs\qccamavs7280-aux-front8.sys']
$sysf='C:\Windows\System32\DriverStore\FileRepository\qccamavs7280.inf_arm64_f308deb90e8ab2f0\qccamavs7280.sys'
$aux='ACPI\QCOM0A99\1C'; $res='HKLM:\SYSTEM\CurrentControlSet\Enum\ACPI\QCOM0A32\1b\Device Parameters\Resources'
$main="$m\CAMP_PCFG_M52_MAIN.bin"; $triple="$m\CAMP_PCFG_M52_TRIPLE.bin"
function Sum256($f){ (Get-FileHash -LiteralPath $f).Hash }
function State($w){
  foreach($p in Get-PnpDevice -PresentOnly | ? {$_.InstanceId -match 'QCOM0A(26|06|99|32|98|25|33)|AVSTREAM'}){ L "$w $($p.InstanceId) $($p.Status) $($p.Problem)" }
  L "$w pcfg=$((Get-ItemProperty $res).PcfgBinaryPath) avs=$((Sum256 $sysf).Substring(0,8))"
}
$fsave="$c\front8-before.json"; $hk=[Microsoft.Win32.Registry]::LocalMachine
function FrontKeys { foreach($k in '{e5323777-f976-4f5b-9b55-b94699c46e44}','{65e8773d-8f56-11d0-a3b9-00a0c9223196}','{6994ad05-93ef-11d0-a3cc-00a0c9223196}'){
  $b="SYSTEM\CurrentControlSet\Control\DeviceClasses\$k"; foreach($n in $hk.OpenSubKey($b).GetSubKeyNames()){ if($n -like '*QCOM_AVStream_7280*'){ $x="$b\$n\#{4FAEAFD4-041B-4E46-85FD-400473891182}\Device Parameters\Profiles"; if($hk.OpenSubKey($x)){ $x } } } } }
function Front8 {
  $o=@(foreach($p in FrontKeys){ foreach($q in $hk.OpenSubKey($p).GetSubKeyNames()){ $k=$hk.OpenSubKey("$p\$q"); foreach($n in $k.GetValueNames()){ $v=[string]$k.GetValue($n); if($v -match '^Pin1:' -and $v -match 'RES==2592, *1944;'){ [pscustomobject]@{Path="$p\$q";Name=$n;Value=$v} } }; $k.Close() } })
  L "front profiles to change: $($o.Count)"; if(-not $o.Count){ if(Test-Path $fsave){ return }; throw 'front profiles not found' }
  if(-not (Test-Path $fsave)){ ConvertTo-Json @($o) | Set-Content $fsave -Encoding UTF8 }
  foreach($x in $o){ $k=$hk.OpenSubKey($x.Path,$true); $k.SetValue($x.Name,($x.Value -replace 'RES==2592, *1944;','RES==3264, 2448;'),'String'); $k.Close() }
}
function FrontBack { if(Test-Path $fsave){ $o=@(Get-Content $fsave -Raw | ConvertFrom-Json | % {$_}); foreach($x in $o){ $k=$hk.OpenSubKey($x.Path,$true); if($k){ $k.SetValue($x.Name,$x.Value,'String'); $k.Close() } }; L "front profiles restored: $($o.Count)" } }
function Check($list){ foreach($k in $list){ if((Sum256 "$d\$k") -ne $files[$k]){ throw "hash $k" } } }
function Add($inf){ $q=pnputil /add-driver $inf /install; $rc=$LASTEXITCODE; L "pnputil $inf rc $rc"; if($rc -notin 0,259,3010){ $q | ? {$_} | % { L "  $_" }; throw 'pnputil' } }
L "start $Mode $(whoami)"
try {
  State 'before'
  if($Mode -ne 'state' -and (Get-Process WindowsCamera -EA 0)){ throw 'Camera app is open' }
  if($Mode -eq 'slot'){
    $cur=(Get-ItemProperty $res).PcfgBinaryPath; if($cur -notin $main,$triple){ throw 'unexpected slot map' }
    Check ($files.Keys | ? {$_ -notlike 'av*'})
    foreach($n in 'com.qti.sensormodule.m52_imx258v5.bin','com.qti.tuned.truly_imx476.bin','SCFG_REAR_M52_IMX258.bin'){ if(-not (Test-Path "$m\$n")){ throw "no $n" } }
    foreach($n in 'CAMI_RES_M52_IMX258.bin','CAMP_PCFG_M52_TRIPLE.bin'){ if(-not (Test-Path "$m\$n")){ Copy-Item "$d\files\$n" $m }; if((Sum256 "$m\$n") -ne $files["files\$n"]){ throw "$n differs" } }
    if(-not (Test-Path $save)){ @{Pcfg=$cur} | ConvertTo-Json | Out-File $save }
    Add "$d\slot-drv\qccamauxsensor7280.inf"
    Set-ItemProperty $res PcfgBinaryPath $triple
  } elseif($Mode -eq 'avs'){
    Check ($files.Keys | ? {$_ -like 'av*'})
    $p=Get-PnpDevice -InstanceId $aux; if($p.Status -ne 'OK'){ throw "third slot is not OK: $($p.Problem)" }
    if((Get-ItemProperty $res).PcfgBinaryPath -ne $triple){ throw 'step 1 is not done' }
    $now=Sum256 $sysf
    if($now -ne $new){
      if($now -ne $orig){ throw "unexpected qccamavs7280.sys $now" }
      if(Test-Path "$sysf.orig"){ if((Sum256 "$sysf.orig") -ne $orig){ throw '.orig differs' } } else { Copy-Item $sysf "$sysf.orig"; if((Sum256 "$sysf.orig") -ne $orig){ throw 'copy .orig' } }
    }
    Add "$d\avs-ext\m52avsaux.inf"
    if($now -ne $new){
      $was="qccamavs7280.sys.was-$(Get-Date -f HHmmss)"; Rename-Item $sysf $was
      try { Copy-Item "$d\avs\qccamavs7280-aux-front8.sys" $sysf; if((Sum256 $sysf) -ne $new){ throw 'copy sys' } }
      catch { if(Test-Path $sysf){ Remove-Item $sysf }; Rename-Item "$(Split-Path $sysf)\$was" 'qccamavs7280.sys'; throw }
    }
    L "sig $((Get-AuthenticodeSignature $sysf).Status)"
    Front8
  } elseif($Mode -eq 'rollback'){
    FrontBack
    if((Sum256 $sysf) -ne $orig){
      if((Sum256 "$sysf.orig") -ne $orig){ throw '.orig differs' }
      $was="qccamavs7280.sys.aux-$(Get-Date -f HHmmss)"; Rename-Item $sysf $was
      try { Copy-Item "$sysf.orig" $sysf; if((Sum256 $sysf) -ne $orig){ throw 'copy orig' } } catch { if(-not (Test-Path $sysf)){ Rename-Item "$(Split-Path $sysf)\$was" 'qccamavs7280.sys' }; throw }
    }
    if(Test-Path $save){ Set-ItemProperty $res PcfgBinaryPath ((Get-Content $save -Raw | ConvertFrom-Json).Pcfg) }
    foreach($x in Get-WindowsDriver -Online | ? {$_.ProviderName -eq 'M52 port' -and ($_.OriginalFileName -like '*\qccamauxsensor7280.inf' -or $_.OriginalFileName -like '*\m52avsaux.inf')}){ pnputil /delete-driver $x.Driver /uninstall | Out-Null; L "removed $($x.Driver) rc $LASTEXITCODE" }
  }
  if($Mode -ne 'state'){ State 'after'; L 'reboot needed' }
} catch { L ("ERR "+$_.Exception.Message) }
L 'end'
