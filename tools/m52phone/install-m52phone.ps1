# m52phone 1.1: service m52phone (calls over QMI, voice path of m52audio 1.3.3: mute, loud speaker, volume) + window "Телефон". Run as administrator on the phone.
# Files first in C:\m52phone-1.1 (m52phone.exe, m52phone-ui.exe). Does not reboot. Undo: uninstall-m52phone.ps1.
$ErrorActionPreference = 'Stop'
$src = 'C:\m52phone-1.1'; $dst = Join-Path $env:ProgramFiles 'm52phone'
$want = @{ 'm52phone.exe' = '5356c8b54de0c4a79d9119a645d1d89807e73924b52a1ef1b588493f6e0ed4b1'; 'm52phone-ui.exe' = '2a98603701a35f5fd09986193373ae2261156d21e0cba06e21764ffa567d3b72' }
foreach ($f in $want.Keys) {
  $h = (Get-FileHash -Algorithm SHA256 (Join-Path $src $f)).Hash.ToLower()
  if ($h -ne $want[$f]) { throw "$f hash $h, expected $($want[$f])" }
  "$f OK"
}
if (Get-Service m52phone -ErrorAction SilentlyContinue) { sc.exe stop m52phone | Out-Null; Start-Sleep 3 }
New-Item -ItemType Directory -Force $dst | Out-Null
foreach ($f in $want.Keys) { Copy-Item (Join-Path $src $f) $dst -Force }
if (-not (Get-Service m52phone -ErrorAction SilentlyContinue)) {
  New-Service -Name m52phone -BinaryPathName "`"$dst\m52phone.exe`"" -StartupType Automatic -DisplayName "M52 Phone" | Out-Null   # quotes kept (sc.exe from PowerShell 5 may lose them)
  sc.exe description m52phone "Calls of the Galaxy M52 without RIL (QMI VOICE), voice path of m52audio" | Out-Null
  sc.exe failure m52phone reset= 86400 actions= restart/5000/restart/5000/restart/5000 | Out-Null
}
New-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Run' -Name 'm52phone-ui' -Value "`"$dst\m52phone-ui.exe`" --background" -PropertyType String -Force | Out-Null
$lnk = Join-Path $env:ProgramData 'Microsoft\Windows\Start Menu\Programs\Телефон.lnk'
$s = (New-Object -ComObject WScript.Shell).CreateShortcut($lnk); $s.TargetPath = "$dst\m52phone-ui.exe"; $s.WorkingDirectory = $dst; $s.Save()
sc.exe start m52phone | Out-Host
Start-Sleep 3
Get-Service m52phone | Format-Table Name, Status, StartType -AutoSize | Out-String
Get-Content C:\m52phone\m52phone.log -Tail 5 -ErrorAction SilentlyContinue
'Done. Open "Телефон" from Start (it also starts at the next logon, hidden, for incoming calls).'
