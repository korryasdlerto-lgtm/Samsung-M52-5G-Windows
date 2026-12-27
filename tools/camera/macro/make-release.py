#!/usr/bin/env python3
"""Makes release/camera3.ps1 and the three .cmd files that start it."""
ps=r'''# Третья камера: широкая (IMX258) или макро (GC5035). Запускать через camera3-macro.cmd / camera3-wide.cmd / camera3-state.cmd
# Сам просит права администратора, запускает macro2.ps1 от имени SYSTEM (без этого нет доступа к ветке Enum) и показывает итог.
param([ValidateSet('macro','wide','state')][string]$To='state')
$ErrorActionPreference='Stop'
$id=[Security.Principal.WindowsIdentity]::GetCurrent()
if(-not (New-Object Security.Principal.WindowsPrincipal $id).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)){
  Start-Process powershell.exe -Verb RunAs -ArgumentList "-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`" -To $To"; exit }
$work='C:\m52phone\cam\macro\macro2.ps1'; $log='C:\m52phone\cam\macro.log'; $task='m52camera3'
try {
  if(-not (Test-Path $work)){ throw "Нет файла $work" }
  if($To -ne 'state' -and (Get-Process WindowsCamera -EA 0)){ throw 'Закройте приложение «Камера» и запустите ещё раз' }
  $was=0; if(Test-Path $log){ $was=@(Get-Content $log).Count }
  $a=New-ScheduledTaskAction -Execute powershell.exe -Argument "-NoProfile -ExecutionPolicy Bypass -File $work -Mode $To"
  $s=New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries
  Register-ScheduledTask -TaskName $task -Action $a -Settings $s -User SYSTEM -RunLevel Highest -Force | Out-Null
  $new=@()
  try {
    Start-ScheduledTask $task
    for($i=0;$i -lt 60;$i++){ Start-Sleep 1; if(Test-Path $log){ $new=@(Get-Content $log | Select-Object -Skip $was); if($new.Count -and $new[-1] -match ' end$'){ break } } }
  } finally { Unregister-ScheduledTask $task -Confirm:$false }
  if(-not $new.Count){ throw 'Задача не запустилась. Подключите зарядку, зарядите телефон хотя бы до 20 % и повторите' }
  if($new[-1] -notmatch ' end$'){ throw "Не дождались конца работы. Журнал: $log" }
  $err=$new | Where-Object { $_ -match ' ERR ' }; if($err){ throw "Ошибка: $err" }
  $now=@($new | Where-Object { $_ -match ' res=' })[-1]
  if($now -match 'GC5035'){ 'Третья камера: МАКРО' } else { 'Третья камера: ШИРОКАЯ' }
  if($To -ne 'state'){ 'Готово. Перезагрузите телефон.' }
} catch { Write-Host $_.Exception.Message -ForegroundColor Red }
Read-Host 'Нажмите Enter'
'''
open('release/camera3.ps1','w',encoding='utf-8-sig',newline='\r\n').write(ps)
for m in ('macro','wide','state'):
    open('release/camera3-%s.cmd'%m,'w',newline='\r\n').write('@powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0camera3.ps1" -To '+m+'\n')
