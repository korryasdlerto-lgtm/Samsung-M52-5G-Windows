# M52: FSSensorGroupName for the rear camera (qccamavs7280.inf sets only FSSensorGroupId). -Mode install|rollback
param([string]$Mode='install')
$ErrorActionPreference='Stop'
$name='Rear facing sensor group'; $n=0
foreach($c in '{e5323777-f976-4f5b-9b55-b94699c46e44}','{65e8773d-8f56-11d0-a3b9-00a0c9223196}','{6994ad05-93ef-11d0-a3cc-00a0c9223196}'){
  $b="SYSTEM\CurrentControlSet\Control\DeviceClasses\$c"
  $root=[Microsoft.Win32.Registry]::LocalMachine.OpenSubKey($b)
  foreach($d in $root.GetSubKeyNames() | Where-Object { $_ -like '*QCOM_AVStream_7280*' }){
    $p="$b\$d\#{5584F823-3830-4CFD-947F-78DE17A8B14C}\Device Parameters"
    $k=[Microsoft.Win32.Registry]::LocalMachine.OpenSubKey($p,$true)
    if(-not $k){ "no key in $c"; continue }
    "$c before: id=$($k.GetValue('FSSensorGroupId')) name=$($k.GetValue('FSSensorGroupName'))"
    if($Mode -eq 'rollback'){ $k.DeleteValue('FSSensorGroupName',$false) } else { $k.SetValue('FSSensorGroupName',$name,'String') }
    "$c after:  name=$($k.GetValue('FSSensorGroupName'))"; $k.Close(); $n++
  }
}
"keys changed: $n"
