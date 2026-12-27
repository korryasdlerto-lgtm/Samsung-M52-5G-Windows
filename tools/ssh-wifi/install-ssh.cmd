@echo off
rem m52 ssh v3 (2026-12-04): installs Win32-OpenSSH ARM64 10.4.0.0p1 (sshd) WITHOUT PowerShell
rem (v2 failed: this Windows image has no .NET Framework 4, powershell.exe does not start). Does what install-sshd.ps1 does with tar/sc/icacls/reg.
rem Files: C:\m52tcm\ssh\OpenSSH-ARM64.zip, C:\m52tcm\ssh\authorized_keys. Log: C:\m52tcm\ssh-install.log. Started detached from install.cmd v20.
rem ssh-done.flag only when sshd is RUNNING, otherwise retried on the next boot.
if exist C:\m52tcm\ssh-done.flag exit /b 0
set L=C:\m52tcm\ssh-install.log
set D=C:\Program Files\OpenSSH
echo ==== ssh v3 %date% %time% >> %L%
if not exist "%D%\sshd.exe" (
  tar -xf C:\m52tcm\ssh\OpenSSH-ARM64.zip -C "C:\Program Files" >> %L% 2>&1
  if exist "%D%" rmdir /s /q "%D%"
  move "C:\Program Files\OpenSSH-ARM64" "%D%" >> %L% 2>&1
)
if not exist "%D%\sshd.exe" (echo sshd.exe missing after unzip >> %L%) else (echo unzip ok >> %L%)
rem program folder: owner Administrators; full Administrators+SYSTEM; read/execute Authenticated Users+Users (Repair-ApplicationFilePermission)
icacls "%D%" /inheritance:r /grant *S-1-5-32-544:(OI)(CI)F /grant *S-1-5-18:(OI)(CI)F /grant *S-1-5-11:(OI)(CI)RX /grant *S-1-5-32-545:(OI)(CI)RX >> %L% 2>&1
icacls "%D%\*" /reset /T /C /Q >> %L% 2>&1
icacls "%D%" /setowner *S-1-5-32-544 /T /C /Q >> %L% 2>&1
echo acl program rc=%errorlevel% >> %L%
sc stop sshd >> %L% 2>&1
sc delete sshd >> %L% 2>&1
sc create sshd binPath= "\"%D%\sshd.exe\"" DisplayName= "OpenSSH SSH Server" start= auto >> %L% 2>&1
echo sc create rc=%errorlevel% >> %L%
sc description sshd "SSH protocol based service to provide secure encrypted communications between two untrusted hosts over unsecure network." >> %L% 2>&1
sc privs sshd SeAssignPrimaryTokenPrivilege/SeTcbPrivilege/SeBackupPrivilege/SeRestorePrivilege/SeImpersonatePrivilege >> %L% 2>&1
sc failure sshd reset= 86400 actions= restart/5000/restart/5000/restart/5000 >> %L% 2>&1
reg add "HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Image File Execution Options\sshd.exe" /v MitigationOptions /t REG_BINARY /d 00000000000000000000000000000000000010 /f >> %L% 2>&1
rem config folder: owner Administrators; full Administrators+SYSTEM; read Authenticated Users (Repair-SSHFolderPermission)
if not exist C:\ProgramData\ssh mkdir C:\ProgramData\ssh
if not exist C:\ProgramData\ssh\sshd_config copy /y "%D%\sshd_config_default" C:\ProgramData\ssh\sshd_config >> %L% 2>&1
copy /y C:\m52tcm\ssh\authorized_keys C:\ProgramData\ssh\administrators_authorized_keys >> %L% 2>&1
icacls C:\ProgramData\ssh /inheritance:r /grant *S-1-5-32-544:(OI)(CI)F /grant *S-1-5-18:(OI)(CI)F /grant *S-1-5-11:(OI)(CI)RX >> %L% 2>&1
icacls C:\ProgramData\ssh\* /reset /T /C /Q >> %L% 2>&1
icacls C:\ProgramData\ssh /setowner *S-1-5-32-544 /T /C /Q >> %L% 2>&1
rem administrators_authorized_keys: only Administrators+SYSTEM
icacls C:\ProgramData\ssh\administrators_authorized_keys /inheritance:r /grant *S-1-5-32-544:F /grant *S-1-5-18:F >> %L% 2>&1
echo acl programdata rc=%errorlevel% >> %L%
rem key also for normal profiles (if the account is not an administrator)
for /d %%U in (C:\Users\*) do (
  if exist "%%U\NTUSER.DAT" (
    if not exist "%%U\.ssh" mkdir "%%U\.ssh"
    copy /y C:\m52tcm\ssh\authorized_keys "%%U\.ssh\authorized_keys" >> %L% 2>&1
  )
)
netsh advfirewall firewall delete rule name="M52-OpenSSH-22" >nul 2>&1
netsh advfirewall firewall add rule name="M52-OpenSSH-22" dir=in action=allow protocol=TCP localport=22 profile=any >> %L% 2>&1
echo firewall rc=%errorlevel% >> %L%
net start sshd >> %L% 2>&1
ping -n 6 127.0.0.1 >nul
sc query sshd >> %L% 2>&1
sc qc sshd >> %L% 2>&1
dir C:\ProgramData\ssh >> %L% 2>&1
if exist C:\ProgramData\ssh\logs type C:\ProgramData\ssh\logs\sshd.log >> %L% 2>&1
sc query sshd | find "RUNNING" >nul && echo ok> C:\m52tcm\ssh-done.flag
if exist C:\m52tcm\ssh-done.flag (echo sshd RUNNING >> %L%) else (echo sshd NOT running, retry next boot >> %L%)
echo ==== end %date% %time% >> %L%
exit /b 0
