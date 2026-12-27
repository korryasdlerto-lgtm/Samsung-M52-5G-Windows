# M52 main camera: hfrprofile.ps1 with its own save file (the profile came back with the driver install of 20.12.2026). Run as admin over ssh. Log: C:\m52phone\cam\hfrprofile.log
#   -Mode trace   : restarts the camera services while the WPP providers of mfsensorgroup/FrameServer are recorded (-Tag names the .etl)
#   -Mode remove  : saves and deletes Profiles\KSCAMERAPROFILE_HighFrameRate,0 of the REAR interface only (3 categories)
#   -Mode rollback: writes the saved values back
param([ValidateSet('trace','remove','rollback')][string]$Mode,[string]$Tag='a')
$ErrorActionPreference='Stop'; $c='C:\m52phone\cam'; $save="$c\hfrprofile-v2.json"
function L($t){ $s="$(Get-Date -f HH:mm:ss) $t"; $s; $s | Out-File "$c\hfrprofile.log" -Append }
$sub='Profiles\KSCAMERAPROFILE_HighFrameRate,0'; $hk=[Microsoft.Win32.Registry]::LocalMachine
function Keys { foreach($k in '{e5323777-f976-4f5b-9b55-b94699c46e44}','{65e8773d-8f56-11d0-a3b9-00a0c9223196}','{6994ad05-93ef-11d0-a3cc-00a0c9223196}'){
  $b="SYSTEM\CurrentControlSet\Control\DeviceClasses\$k"; foreach($d in $hk.OpenSubKey($b).GetSubKeyNames()){ if($d -like '*QCOM_AVStream_7280*'){ "$b\$d\#{5584F823-3830-4CFD-947F-78DE17A8B14C}\Device Parameters" } } } }
if($Mode -eq 'trace'){
  $etl="$c\fsgroup-$Tag.etl"; if(Test-Path $etl){throw "$etl exists"}
  $pf="$c\fsgroup.pf"; 0,1,2,3,5,7,12 | % { '{{000000{0}-0dc9-401d-b9b8-05e4eca4977e}} 0xffffffff 5' -f ('{0:d2}' -f $_) } | Set-Content $pf -Encoding ascii
  L ("logman "+((logman start m52fsg -pf $pf -o $etl -bs 512 -nb 32 128 -ets) -join ' '))
  try { foreach($s in 'FrameServerMonitor','FrameServer'){ if((Get-Service $s).Status -ne 'Stopped'){ Stop-Service $s -Force; L "stopped $s" } }
    foreach($s in 'FrameServer','FrameServerMonitor'){ Start-Service $s; L "started $s" }; Start-Sleep 12 } finally { logman stop m52fsg -ets | Out-Null }
  L "etl $((Get-Item $etl).Length)"
} elseif($Mode -eq 'remove'){
  if(Test-Path $save){throw 'already saved'}
  $o=@(foreach($p in Keys){ $k=$hk.OpenSubKey("$p\$sub"); if($k){ if($k.SubKeyCount){throw 'has subkeys'}; foreach($n in $k.GetValueNames()){ if("$($k.GetValueKind($n))" -ne 'String'){throw "kind $n"}; [pscustomobject]@{Path=$p;Name=$n;Value=[string]$k.GetValue($n)} }; $k.Close() } })
  if(-not $o.Count){throw 'nothing to save'}
  ConvertTo-Json @($o) | Set-Content $save -Encoding UTF8; L "saved $($o.Count) values"
  foreach($p in ($o.Path | select -Unique)){ $k=$hk.OpenSubKey($p,$true); $k.DeleteSubKey($sub); $k.Close(); L "deleted in $($p.Substring(47,10))" }
} else {
  foreach($x in (Get-Content $save -Raw | ConvertFrom-Json)){ $k=$hk.OpenSubKey($x.Path,$true).CreateSubKey($sub); $k.SetValue($x.Name,$x.Value,'String'); $k.Close() }; L 'restored'
}
