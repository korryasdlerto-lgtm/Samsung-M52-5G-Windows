# m52phone 1.1 update (from 1.0.1): loud speaker and volume in a call (needs m52audio 1.3.3), volume keys of the phone during a call.
# Files first in C:\m52phone-1.1. Keeps the 1.0.1 exes next to them as *.exe.1.0.1. Does not reboot.
# Back to 1.0.1: stop the service and the window, copy the *.exe.1.0.1 back over the .exe, start the service.
$ErrorActionPreference = 'Stop'
$src = 'C:\m52phone-1.1'; $dst = Join-Path $env:ProgramFiles 'm52phone'
$want = @{ 'm52phone.exe' = '5356c8b54de0c4a79d9119a645d1d89807e73924b52a1ef1b588493f6e0ed4b1'; 'm52phone-ui.exe' = '2a98603701a35f5fd09986193373ae2261156d21e0cba06e21764ffa567d3b72' }
foreach ($f in $want.Keys) {
  $h = (Get-FileHash -Algorithm SHA256 (Join-Path $src $f)).Hash.ToLower()
  if ($h -ne $want[$f]) { throw "$f hash $h, expected $($want[$f])" }
  "$f OK"
}
if (-not (Get-Service m52phone -ErrorAction SilentlyContinue)) { throw 'm52phone is not installed: run install-m52phone.ps1 first' }
sc.exe stop m52phone | Out-Null
Get-Process m52phone-ui -ErrorAction SilentlyContinue | Stop-Process -Force
Start-Sleep 3
foreach ($f in $want.Keys) {
  $old = Join-Path $dst "$f.1.0.1"
  if (-not (Test-Path $old)) { Copy-Item (Join-Path $dst $f) $old }
  Copy-Item (Join-Path $src $f) $dst -Force
}
sc.exe start m52phone | Out-Host
Start-Sleep 3
Get-ChildItem $dst | Format-Table Name, Length -AutoSize | Out-String
Get-Service m52phone | Format-Table Name, Status -AutoSize | Out-String
Get-Content C:\m52phone\m52phone.log -Tail 5 -ErrorAction SilentlyContinue
'Done. Open "Телефон" from Start once (the window was closed by the update).'
