@echo off
rem v6: pagefile + LowerFilters; schedule C:\m52tcm\dump.cmd 3 minutes after every boot (SYSTEM) to collect device lists without typing.
set L=C:\m52tcm\install.log
echo ==== v6 %date% %time% >> %L%
reg add "HKLM\SYSTEM\CurrentControlSet\Control\Session Manager\Memory Management" /v PagingFiles /t REG_MULTI_SZ /d "C:\pagefile.sys 4096 6144" /f >> %L% 2>&1
reg add "HKLM\SYSTEM\CurrentControlSet\Enum\ACPI\SYNA3908\2&daba3ff&0" /v LowerFilters /t REG_MULTI_SZ /d vhf /f >> %L% 2>&1
echo basic regs rc=%errorlevel% >> %L%
if exist C:\m52tcm\task.flag goto fin
schtasks /create /tn M52Dump /sc onstart /delay 0003:00 /ru SYSTEM /rl HIGHEST /f /tr "cmd /c C:\m52tcm\dump.cmd" >> %L% 2>&1
echo task rc=%errorlevel% >> %L%
echo done> C:\m52tcm\task.flag
:fin
echo ==== end >> %L%
exit /b 0
