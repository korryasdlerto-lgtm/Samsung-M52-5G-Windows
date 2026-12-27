# m52audio 1.5.1 (1.5.0 + start pause 40 s instead of 180, failures of the first three minutes are not counted). Run as administrator on the phone.
# -Mode install: check hashes, install next to 1.5.0; the voice data of 1.5.0 in the registry stays as it is. Reboot needed, the script does not reboot.
# -Mode delay -Seconds N: start pause from the next start on, 0..180, 0 = none. -Mode status: what the driver reports.
param([ValidateSet('install','delay','status')][string]$Mode = 'status', [ValidateRange(0,180)][int]$Seconds = 40)
$ErrorActionPreference = 'Stop'
$d = 'C:\m52audio-1.5.1'
$k = 'HKLM:\SYSTEM\CurrentControlSet\Services\m52audio\Parameters'
$r = 'HKLM:\SYSTEM\CurrentControlSet\Services\m52audio\Result'
$want = @{
  'm52audio.sys' = '01a805df5c5beacf6d155612468743777cf9b8c3a2cc28169e43f6c4e6afd1f3'
  'm52audio.cat' = 'a65091bb781fb11ff31ad4002e99860f360e801154c4a2fb6040b9e665333df2'
  'm52audio.inf' = 'cfa5d765c57a58d774edac145a238889afba0da1052596297ffe324d36a8cdce'
}
if ($Mode -eq 'install') {
  foreach ($f in $want.Keys) {
    $x = (Get-FileHash -Algorithm SHA256 (Join-Path $d $f)).Hash.ToLower()
    if ($x -ne $want[$f]) { throw "$f hash $x, expected $($want[$f])" }
    "$f OK"
  }
  if (-not (Test-Path $k)) { throw 'm52audio Parameters key not found' }
  pnputil /add-driver (Join-Path $d 'm52audio.inf') /install
  if ($LASTEXITCODE -notin 0, 259, 3010) { throw "pnputil $LASTEXITCODE" }
  'Installed. Reboot needed. Rollback: pnputil /delete-driver oemNN.inf of 1.5.1 /uninstall, then reboot (1.5.0 stays in the store).'
}
if ($Mode -eq 'delay') { New-ItemProperty $k StartDelay -PropertyType DWord -Value $Seconds -Force | Out-Null; "StartDelay = $Seconds from the next start on" }
Get-ItemProperty $k | Select-Object StartDelay, Guard, MicGuard, EarGuard, NsGuard, VoiceNs | Format-List
Get-ItemProperty $r | Select-Object StartDelaySeen, FirstOnMs, EarlyFails, StartResult, Fails, MicStartResult, MicFails, EarStartResult, EarFails, VoiceStartResult, VoiceFails, LastError | Format-List
pnputil /enum-drivers /class MEDIA | Select-String -Context 1,6 'm52audio'
