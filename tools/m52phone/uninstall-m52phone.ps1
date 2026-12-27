# Removes m52phone 1.0: service, autostart of the window, Start menu entry, files. VoiceCall/VoiceMute of m52audio back to 0.
$ErrorActionPreference = 'Continue'
$dst = Join-Path $env:ProgramFiles 'm52phone'
sc.exe stop m52phone | Out-Null; Start-Sleep 3
sc.exe delete m52phone | Out-Host
Get-Process m52phone-ui -ErrorAction SilentlyContinue | Stop-Process -Force
Remove-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Run' -Name 'm52phone-ui' -ErrorAction SilentlyContinue
Remove-Item (Join-Path $env:ProgramData 'Microsoft\Windows\Start Menu\Programs\Телефон.lnk') -ErrorAction SilentlyContinue
Remove-Item $dst -Recurse -Force -ErrorAction SilentlyContinue
foreach ($v in 'VoiceCall', 'VoiceMute') { Set-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Services\m52audio\Parameters' -Name $v -Value 0 -Type DWord }
'Removed (log C:\m52phone\m52phone.log kept).'
