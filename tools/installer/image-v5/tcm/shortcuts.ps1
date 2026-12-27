# Start menu tiles of v5 (UTF-8 with BOM)
$m=Join-Path $env:ProgramData 'Microsoft\Windows\Start Menu\Programs'; $w=New-Object -ComObject WScript.Shell
foreach($x in @(
 @('Телефон','C:\Program Files\m52phone\m52phone-ui.exe'),@('Фонарик','C:\Program Files\m52phone\m52torch.exe'),
 @('Третья камера - макро','C:\m52phone\cam\camera3\camera3-macro.cmd'),@('Третья камера - широкая','C:\m52phone\cam\camera3\camera3-wide.cmd'))){
 $s=$w.CreateShortcut((Join-Path $m "$($x[0]).lnk")); $s.TargetPath=$x[1]; $s.WorkingDirectory=Split-Path $x[1]; $s.Save(); "shortcut $($x[1])" }
