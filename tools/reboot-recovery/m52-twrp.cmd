@echo off
rem M52: restart into recovery (TWRP). Needs administrator rights (asks for them itself).
rem Creates \EFI\m52\twrp.flg on the ESP and restarts; the M52 UEFI (M52RebootModeDxe v4) deletes the flag at the next
rem boot, writes IMEM restart_reason 0x77665502 and warm-resets into recovery. Log: C:\m52tcm\twrp\twrp.log
rem v2: without administrator rights it restarts itself elevated (UAC prompt) through a small VBScript (no PowerShell in this image).
fltmc >nul 2>&1
if errorlevel 1 (
  echo CreateObject^("Shell.Application"^).ShellExecute "%~f0", "", "", "runas", 1 > "%TEMP%\m52-twrp-elevate.vbs"
  wscript "%TEMP%\m52-twrp-elevate.vbs"
  exit /b 0
)
set G=C:\m52tcm\twrp\twrp.log
echo ==== %date% %time% >> %G%
set E=
for %%L in (Q R S T U V W Y Z) do if not exist %%L:\ if not defined E set E=%%L
if not defined E (echo no free drive letter >> %G% & echo No free drive letter & pause & exit /b 1)
mountvol %E%: /s >> %G% 2>&1
if not exist %E%:\EFI (echo cannot mount ESP, run as administrator >> %G% & echo Cannot mount ESP: run as administrator & pause & exit /b 1)
if not exist %E%:\EFI\m52 mkdir %E%:\EFI\m52
echo twrp> %E%:\EFI\m52\twrp.flg
dir %E%:\EFI\m52 >> %G% 2>&1
mountvol %E%: /d >> %G% 2>&1
echo restart >> %G%
shutdown /r /t 0
