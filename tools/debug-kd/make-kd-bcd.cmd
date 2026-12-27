@echo off
rem M52: enable KDNET kernel debugging in a COPY of the phone BCD (file BCD next to this script).
rem Run as Administrator. Changes only the file .\BCD in this folder.
cd /d "%~dp0"
certutil -hashfile BCD SHA256 > hash-before.txt
bcdedit /store BCD /enum all /v > enum-before.txt
bcdedit /store BCD /dbgsettings NET BUSPARAMS:1 KEY:1.2.3.4 HOSTIP:169.254.255.255 PORT:50000 NODHCP > log.txt 2>&1
bcdedit /store BCD /set {default} debug on >> log.txt 2>&1
bcdedit /store BCD /enum all /v > enum-after.txt
certutil -hashfile BCD SHA256 > hash-after.txt
type log.txt
echo.
echo Done. Bring this whole folder back to the Linux PC.
pause
