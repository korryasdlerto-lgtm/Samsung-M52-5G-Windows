@echo off
rem Installs Win32-OpenSSH ARM64 (sshd) once. Started at boot by a service (like install.cmd). Log: C:\m52tcm\ssh-install.log
rem Needs: C:\m52tcm\ssh\OpenSSH-ARM64.zip, optional C:\m52tcm\ssh\authorized_keys (public keys, one per line).
if exist C:\m52tcm\ssh-done.flag exit /b 0
set L=C:\m52tcm\ssh-install.log
echo ==== %date% %time% >> %L%
if not exist "C:\Program Files\OpenSSH\sshd.exe" powershell -NoProfile -ExecutionPolicy Bypass -Command "Expand-Archive -Force C:\m52tcm\ssh\OpenSSH-ARM64.zip 'C:\Program Files'; if (Test-Path 'C:\Program Files\OpenSSH') { Remove-Item -Recurse -Force 'C:\Program Files\OpenSSH' }; Rename-Item 'C:\Program Files\OpenSSH-ARM64' 'OpenSSH'" >> %L% 2>&1
powershell -NoProfile -ExecutionPolicy Bypass -File "C:\Program Files\OpenSSH\install-sshd.ps1" >> %L% 2>&1
if not exist C:\ProgramData\ssh mkdir C:\ProgramData\ssh
if exist C:\m52tcm\ssh\authorized_keys (
  copy /y C:\m52tcm\ssh\authorized_keys C:\ProgramData\ssh\administrators_authorized_keys >> %L% 2>&1
  icacls C:\ProgramData\ssh\administrators_authorized_keys /inheritance:r /grant "Administrators:F" /grant "SYSTEM:F" >> %L% 2>&1
)
netsh advfirewall firewall add rule name="OpenSSH-Server-In-TCP" dir=in action=allow protocol=TCP localport=22 >> %L% 2>&1
sc config sshd start= auto >> %L% 2>&1
net start sshd >> %L% 2>&1
sc query sshd >> %L% 2>&1
echo sshd rc=%errorlevel% >> %L%
echo ok> C:\m52tcm\ssh-done.flag
echo ==== end >> %L%
