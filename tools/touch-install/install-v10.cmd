@echo off
rem v10: PIL HypProtectionEnabled back to 1 (v9 test with 0 changed nothing). v8: disable qcipa (IPA hangs PnP surprise-removal). v7: delete M52Dump task (pnputil may hang on the PnP lock), disable sleep / Modern Standby / screen-off / hibernate (the PnP power-transition watchdog bugchecks 0x9F ~4 min after boot), shorter service kill timeout, keep v6 items.
set L=C:\m52tcm\install.log
echo ==== v10 %date% %time% >> %L%
reg add "HKLM\SYSTEM\CurrentControlSet\Control\Session Manager\Memory Management" /v PagingFiles /t REG_MULTI_SZ /d "C:\pagefile.sys 4096 6144" /f >> %L% 2>&1
reg add "HKLM\SYSTEM\CurrentControlSet\Enum\ACPI\SYNA3908\2&daba3ff&0" /v LowerFilters /t REG_MULTI_SZ /d vhf /f >> %L% 2>&1
echo basic regs rc=%errorlevel% >> %L%
rem --- no Modern Standby / hibernate / fast startup ---
reg add "HKLM\SYSTEM\CurrentControlSet\Control\Power" /v PlatformAoAcOverride /t REG_DWORD /d 0 /f >> %L% 2>&1
reg add "HKLM\SYSTEM\CurrentControlSet\Control\Session Manager\Power" /v HiberbootEnabled /t REG_DWORD /d 0 /f >> %L% 2>&1
reg add "HKLM\SYSTEM\CurrentControlSet\Control\Power" /v HibernateEnabled /t REG_DWORD /d 0 /f >> %L% 2>&1
reg add "HKLM\SYSTEM\CurrentControlSet\Control" /v WaitToKillServiceTimeout /t REG_SZ /d 2000 /f >> %L% 2>&1
echo power regs rc=%errorlevel% >> %L%
rem --- never sleep, never turn the screen off ---
powercfg /change standby-timeout-ac 0 >> %L% 2>&1
powercfg /change standby-timeout-dc 0 >> %L% 2>&1
powercfg /change monitor-timeout-ac 0 >> %L% 2>&1
powercfg /change monitor-timeout-dc 0 >> %L% 2>&1
powercfg /change hibernate-timeout-ac 0 >> %L% 2>&1
powercfg /change hibernate-timeout-dc 0 >> %L% 2>&1
powercfg /hibernate off >> %L% 2>&1
powercfg /setacvalueindex SCHEME_CURRENT SUB_VIDEO VIDEOIDLE 0 >> %L% 2>&1
powercfg /setdcvalueindex SCHEME_CURRENT SUB_VIDEO VIDEOIDLE 0 >> %L% 2>&1
powercfg /setacvalueindex SCHEME_CURRENT SUB_SLEEP STANDBYIDLE 0 >> %L% 2>&1
powercfg /setdcvalueindex SCHEME_CURRENT SUB_SLEEP STANDBYIDLE 0 >> %L% 2>&1
powercfg /setactive SCHEME_CURRENT >> %L% 2>&1
echo powercfg rc=%errorlevel% >> %L%
reg add "HKLM\SYSTEM\CurrentControlSet\Services\qcipa" /v Start /t REG_DWORD /d 4 /f >> %L% 2>&1
echo qcipa disable rc=%errorlevel% >> %L%
reg add "HKLM\SYSTEM\CurrentControlSet\Enum\ACPI\QCOM06E0\2&daba3ff&0\Device Parameters\PilConfig" /v HypProtectionEnabled /t REG_DWORD /d 1 /f >> %L% 2>&1
echo pil hypprot=1 rc=%errorlevel% >> %L%
schtasks /delete /tn M52Dump /f >> %L% 2>&1
echo task delete rc=%errorlevel% >> %L%
echo ==== end >> %L%
exit /b 0
