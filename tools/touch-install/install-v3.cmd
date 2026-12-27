@echo off
rem v3 (reg-based): pnputil /add-driver fails with 0x570 (cannot create C:\Windows\TEMP\{guid}).
rem Add LowerFilters=vhf directly to the device instance key (vhf.sys and service vhf exist; m52tcm.sys is already in the driver store).
if exist C:\m52tcm\done2.flag exit /b 0
set L=C:\m52tcm\install.log
echo ==== v3 %date% %time% >> %L%
reg add "HKLM\SYSTEM\CurrentControlSet\Enum\ACPI\SYNA3908\2&daba3ff&0" /v LowerFilters /t REG_MULTI_SZ /d vhf /f >> %L% 2>&1
set RC=%errorlevel%
echo reg add rc=%RC% >> %L%
reg query "HKLM\SYSTEM\CurrentControlSet\Enum\ACPI\SYNA3908\2&daba3ff&0" /v LowerFilters >> %L% 2>&1
reg query "HKLM\SYSTEM\CurrentControlSet\Services\vhf" /v Start >> %L% 2>&1
reg query "HKLM\SYSTEM\CurrentControlSet\Services\m52tcm" /v ImagePath >> %L% 2>&1
pnputil /restart-device "ACPI\SYNA3908\2&daba3ff&0" >> %L% 2>&1
echo restart-device rc=%errorlevel% >> %L%
pnputil /enum-devices /instanceid "ACPI\SYNA3908\2&daba3ff&0" >> %L% 2>&1
if %RC%==0 echo ok> C:\m52tcm\done2.flag
echo ==== end >> %L%
