@echo off
rem v5: pagefile + LowerFilters (as v4) + one-time reset of the display scale of every user profile (200 percent).
set L=C:\m52tcm\install.log
echo ==== v5 %date% %time% >> %L%
reg add "HKLM\SYSTEM\CurrentControlSet\Control\Session Manager\Memory Management" /v PagingFiles /t REG_MULTI_SZ /d "C:\pagefile.sys 4096 6144" /f >> %L% 2>&1
reg add "HKLM\SYSTEM\CurrentControlSet\Enum\ACPI\SYNA3908\2&daba3ff&0" /v LowerFilters /t REG_MULTI_SZ /d vhf /f >> %L% 2>&1
echo basic regs rc=%errorlevel% >> %L%
if exist C:\m52tcm\dpi-fix.flag goto fin
for /d %%U in (C:\Users\*) do call :fixdpi "%%U"
echo done> C:\m52tcm\dpi-fix.flag
:fin
echo ==== end >> %L%
exit /b 0
:fixdpi
if not exist "%~1\NTUSER.DAT" exit /b 0
echo dpi fix for %~1 >> %L%
reg load HKU\M52TMP "%~1\NTUSER.DAT" >> %L% 2>&1
if errorlevel 1 exit /b 0
reg add "HKU\M52TMP\Control Panel\Desktop" /v LogPixels /t REG_DWORD /d 192 /f >> %L% 2>&1
reg add "HKU\M52TMP\Control Panel\Desktop" /v Win8DpiScaling /t REG_DWORD /d 1 /f >> %L% 2>&1
reg delete "HKU\M52TMP\Control Panel\Desktop\PerMonitorSettings" /f >> %L% 2>&1
reg delete "HKU\M52TMP\Control Panel\Desktop\WindowMetrics" /v AppliedDPI /f >> %L% 2>&1
reg unload HKU\M52TMP >> %L% 2>&1
exit /b 0
