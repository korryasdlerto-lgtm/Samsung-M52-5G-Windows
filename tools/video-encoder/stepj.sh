# synthetic 4K, one step: stepi.sh W H frames kbps scenario(9 leave alone) name
source "$M52_PORT/Win11/phone-access/run.sh"
T=60 run <<P
if(Get-Process WindowsCamera -EA 0){ 'CAMERA APP OPEN, stop'; return }
\$t0=Get-Date; "start \$(\$t0.ToString('HH:mm:ss')) $6"
\$p=Start-Process C:\\m52enc\\m52encg.exe -ArgumentList '$1 $2 30 $3 $4 9 77 C:\\m52enc\\$6.log 9 0 $7 51 1 $5' -PassThru -WindowStyle Hidden; \$null=\$p.Handle
if(-not \$p.WaitForExit(32000)){ 'still running after 32 s, stopping my process'; Stop-Process -Id \$p.Id -Force } else { "exit code \$(\$p.ExitCode)" }
Get-Content C:\\m52enc\\$6.log | Select-Object -Last 24; Start-Sleep 5
Get-ChildItem C:\\Windows\\LiveKernelReports -Recurse -Filter *.dmp -EA 0 | Where-Object LastWriteTime -gt \$t0 | ForEach-Object { "NEW REPORT \$(\$_.Name)"; Copy-Item \$_.FullName ('C:\\m52enc\\copy-$6-'+\$_.Name) }
"boot \$((Get-CimInstance Win32_OperatingSystem).LastBootUpTime)"
P
