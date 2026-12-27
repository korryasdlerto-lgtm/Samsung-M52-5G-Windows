# stepe.sh w h fps frames kbps bframes profile [mode gop dll] : one direct-encoder step, then checks for GPU hang reports (a copy is kept in C:\m52enc)
source "$M52_PORT/Win11/phone-access/run.sh"
T=60 run <<E
if(Get-Process WindowsCamera -EA 0){ 'camera open, stop'; return }
\$t=Get-Date; & C:\\m52enc\\m52ence.exe $1 $2 $3 $4 $5 $6 $7 C:\\m52enc\\m52encd.log $8 $9 ${10} 2>&1 | ForEach-Object { "\$_" }; "exit code \$LASTEXITCODE"
Start-Sleep 4
Get-ChildItem C:\\Windows\\LiveKernelReports -Recurse -File -EA 0 | Where-Object LastWriteTime -gt \$t | ForEach-Object { "NEW REPORT \$(\$_.Name) \$(\$_.Length)"; Copy-Item \$_.FullName C:\\m52enc\\ -EA 0 }
Get-WinEvent -FilterHashtable @{LogName='System','Application';StartTime=\$t} -EA 0 | Where-Object { \$_.ProviderName -match 'Display|dxg|Error Rep|WHEA' } | ForEach-Object { \$m=\$_.Message -replace '\\s+',' '; "EV \$(\$_.ProviderName) \$(\$_.Id) \$(\$m.Substring(0,[Math]::Min(150,\$m.Length)))" }
E
