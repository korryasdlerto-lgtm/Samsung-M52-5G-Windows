# one step: steph.sh W H secs kbps flags name ; capture engine test
source "$M52_PORT/Win11/phone-access/run.sh"
T=80 run <<P
if(Get-Process WindowsCamera -EA 0){ 'CAMERA APP OPEN, stop'; return }
\$t0=Get-Date; "start \$(\$t0.ToString('HH:mm:ss')) $6"
\$p=Start-Process C:\\m52enc\\m52cape4.exe -ArgumentList '$1 $2 $3 $4 $5 C:\\m52enc\\$6.mp4 C:\\m52enc\\$6.log x' -PassThru -WindowStyle Hidden; \$null=\$p.Handle
if(-not \$p.WaitForExit(50000)){ 'still running after 50 s, stopping my process'; Stop-Process -Id \$p.Id -Force } else { "exit code \$(\$p.ExitCode)" }
Get-Content C:\\m52enc\\$6.log | Select-Object -Last 75
"mp4 \$((Get-Item C:\\m52enc\\$6.mp4 -EA 0).Length)"; Start-Sleep 5
Get-ChildItem C:\\Windows\\LiveKernelReports -Recurse -Filter *.dmp -EA 0 | Where-Object LastWriteTime -gt \$t0 | ForEach-Object { "NEW REPORT \$(\$_.Name)"; Copy-Item \$_.FullName ('C:\\m52enc\\copy-$6-'+\$_.Name) }
"boot \$((Get-CimInstance Win32_OperatingSystem).LastBootUpTime)"
P
