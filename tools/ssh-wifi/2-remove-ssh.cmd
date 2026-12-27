@echo off
set "M52SELF=%~f0"
chcp 65001 >nul
rem m52 ssh add-on v1 (2026-12-26): removes the ssh server, the firewall rule and the key.
fltmc >nul 2>&1
if not errorlevel 1 goto admin
if "%~1"=="elevated" goto noadmin
powershell -NoProfile -Command "Start-Process -FilePath $env:ComSpec -ArgumentList ('/c \"\"' + $env:M52SELF + '\" elevated\"') -Verb RunAs"
if errorlevel 1 goto noadmin
exit /b 0
:noadmin
echo Нужны права администратора: нажмите на файл и выберите "Запуск от имени администратора".
pause
exit /b 1
:admin
sc stop sshd >nul 2>&1
ping -n 4 127.0.0.1 >nul
taskkill /f /im sshd.exe >nul 2>&1
sc delete sshd >nul 2>&1
netsh advfirewall firewall delete rule name="M52-OpenSSH-22" >nul 2>&1
rem only the files of this add-on; other files stay
del /q C:\m52tcm\ssh\install-ssh.cmd C:\m52tcm\ssh\iplog.cmd C:\m52tcm\ssh\authorized_keys C:\m52tcm\ssh\OpenSSH-ARM64.zip C:\m52tcm\ssh-done.flag C:\m52tcm\ip.txt >nul 2>&1
del /q C:\ProgramData\ssh\administrators_authorized_keys >nul 2>&1
for /d %%U in (C:\Users\*) do if exist "%%U\.ssh\authorized_keys" fc /b "%%U\.ssh\authorized_keys" "%~dp0files\authorized_keys" >nul 2>&1 && del /q "%%U\.ssh\authorized_keys"
sc query sshd >nul 2>&1
if errorlevel 1 (echo SSH удалён.) else (echo Служба исчезнет после перезагрузки телефона.)
pause
exit /b 0
