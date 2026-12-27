# one step: stepg.sh W H secs kbps direct(0/1) name
source "$M52_PORT/Win11/phone-access/run.sh"
T=70 run <<P
if(Get-Process WindowsCamera -EA 0){ 'CAMERA APP OPEN, stop'; return }
\$t0=Get-Date; "start \$(\$t0.ToString('HH:mm:ss')) $6"
\$p=Start-Process C:\\m52enc\\m52camg4.exe -ArgumentList 'enc $1 $2 $3 pv $4 C:\\m52enc\\$6.mp4 C:\\m52enc\\$6.log $5' -PassThru -WindowStyle Hidden; \$null=\$p.Handle
if(-not \$p.WaitForExit(45000)){ 'still running after 45 s, stopping my process'; Stop-Process -Id \$p.Id -Force } else { "exit code \$(\$p.ExitCode)" }
Get-Content C:\\m52enc\\$6.log | Select-Object -Last 16
"mp4 \$((Get-Item C:\\m52enc\\$6.mp4 -EA 0).Length)"; Start-Sleep 5
Get-ChildItem C:\\Windows\\LiveKernelReports -Recurse -Filter *.dmp -EA 0 | Where-Object LastWriteTime -gt \$t0 | ForEach-Object { "NEW REPORT \$(\$_.Name)"; Copy-Item \$_.FullName ('C:\\m52enc\\copy-$6-'+\$_.Name) }
"boot \$((Get-CimInstance Win32_OperatingSystem).LastBootUpTime)"
P
