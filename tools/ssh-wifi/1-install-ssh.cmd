@echo off
set "M52SELF=%~f0"
chcp 65001 >nul
rem m52 ssh add-on v1 (2026-12-26): copies the ssh folder that the public image v1-v5 does not have and runs install-ssh.cmd v3.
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
set "SRC=%~dp0files"
set "DST=C:\m52tcm\ssh"
for %%F in (install-ssh.cmd iplog.cmd authorized_keys OpenSSH-ARM64.zip) do if not exist "%SRC%\%%F" goto nofiles
if not exist "%DST%" mkdir "%DST%"
for %%F in (install-ssh.cmd iplog.cmd authorized_keys OpenSSH-ARM64.zip) do copy /y "%SRC%\%%F" "%DST%\%%F" >nul || goto nocopy
echo Устанавливаю SSH, это займёт до минуты...
cmd /c "%DST%\install-ssh.cmd"
if not exist C:\m52tcm\ssh-done.flag goto failed
start "m52ip" /min cmd /c "%DST%\iplog.cmd"
echo.
echo ГОТОВО, SSH работает. Запишите пользователя, IPv4 и отпечаток ключа.
echo.
echo Пользователь: %USERNAME%
ipconfig | findstr /c:"IPv4"
"C:\Program Files\OpenSSH\ssh-keygen.exe" -l -f C:\ProgramData\ssh\ssh_host_ed25519_key.pub
echo.
pause
exit /b 0
:nofiles
echo ОШИБКА: рядом нет папки files со всеми файлами. Скопируйте всю папку дополнения целиком.
pause
exit /b 1
:nocopy
echo ОШИБКА: не удалось скопировать файлы в %DST%.
pause
exit /b 1
:failed
echo ОШИБКА: SSH не запустился. Причина в файле C:\m52tcm\ssh-install.log
pause
exit /b 1
