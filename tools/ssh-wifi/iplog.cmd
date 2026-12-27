@echo off
rem m52 ssh v2: every boot, after ~2 minutes (Wi-Fi connected), write the IP address and sshd state to C:\m52tcm\ip.txt (read it from TWRP).
ping -n 121 127.0.0.1 >nul
echo ==== %date% %time% > C:\m52tcm\ip.txt
ipconfig >> C:\m52tcm\ip.txt 2>&1
sc query sshd >> C:\m52tcm\ip.txt 2>&1
netstat -an | find ":22 " >> C:\m52tcm\ip.txt 2>&1
whoami /all >nul 2>&1
net user >> C:\m52tcm\ip.txt 2>&1
net localgroup >> C:\m52tcm\ip.txt 2>&1
exit /b 0
