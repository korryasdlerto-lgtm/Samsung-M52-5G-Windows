# SYSTEM one-shot task. Rear camera driver v2 (reads slot 0 of the platform table). Works fully after a reboot. Log: C:\m52phone\cam\rear2.log
#   -Mode install : checks hashes, pnputil adds rear-drv-v2 (1.0.1.0); the old package 1.0.0.0 stays in the DriverStore
#   -Mode rollback: removes only the 1.0.1.0 package, Windows returns to 1.0.0.0
param([ValidateSet('install','rollback')][string]$Mode='install')
$ErrorActionPreference='Stop'
$log='C:\m52phone\cam\rear2.log'; function L($t){ "$(Get-Date -f HH:mm:ss) $t" | Out-File $log -Append }
function State($w){
  $p=Get-PnpDevice -PresentOnly | ? {$_.InstanceId -like 'ACPI\QCOM0A26\*'}
  $k=@{}; Get-PnpDeviceProperty -InstanceId $p.InstanceId -KeyName DEVPKEY_Device_DriverVersion,DEVPKEY_Device_DriverInfPath | % { $k[$_.KeyName]=$_.Data }
  L "$w CAMS=$($p.Status) $($p.Problem) ver=$($k['DEVPKEY_Device_DriverVersion']) inf=$($k['DEVPKEY_Device_DriverInfPath'])"
}
L "start $Mode $(whoami)"
$d='C:\m52phone\cam\rear-drv-v2'
$files=@{
 'qccamrearsensor7280.sys'='4BF3F437D2AE50D2203CBE22C53104A0A65300D34D997E00AF187764D380769E'
 'qccamrearsensor7280.inf'='CE523DF472B33EBADB6CF129AA8CBB9E50B2E3BE8A1AB28C40C33768EEEB6AAA'
 'qccamrearsensor7280.cat'='F0CFAC3380FA0F373D7750D53A756419A8CBC5DC9F28BBBC53CF8ADE084F2492'
}
try {
  State 'before'
  if($Mode -eq 'install'){
    foreach($k in $files.Keys){ if((Get-FileHash "$d\$k").Hash -ne $files[$k]){throw "hash $k"} }
    $o=pnputil /add-driver "$d\qccamrearsensor7280.inf" /install; L "pnputil rc $LASTEXITCODE"; $o | ? {$_} | % { L "  $_" }
  } else {
    foreach($x in Get-WindowsDriver -Online | ? {$_.OriginalFileName -like '*\qccamrearsensor7280.inf' -and $_.Version -eq '1.0.1.0'}){ pnputil /delete-driver $x.Driver /uninstall | Out-Null; L "removed $($x.Driver) rc $LASTEXITCODE" }
    pnputil /scan-devices | Out-Null
  }
  State 'after'
  Get-WindowsDriver -Online | ? {$_.OriginalFileName -like '*\qccamrearsensor7280.inf'} | % { L "store $($_.Driver) $($_.Version)" }
  $s=(Get-ItemProperty HKLM:\SYSTEM\CurrentControlSet\Services\CameraRearSensor).ImagePath; L "image $s"
  $f=$s -replace '^\\SystemRoot',$env:SystemRoot; L "image hash $((Get-FileHash $f).Hash.Substring(0,8))"
} catch { L ("ERR "+$_.Exception.Message) }
L 'end'
