@echo off
rem v4: first make the page file bigger (Windows sees only ~2.75 GB RAM, commit limit is exhausted), then LowerFilters for the touch driver.
rem The pagefile line goes FIRST: later reg.exe/pnputil runs failed with low memory (log stopped after the first command).
set L=C:\m52tcm\install.log
echo ==== v4 %date% %time% >> %L%
reg add "HKLM\SYSTEM\CurrentControlSet\Control\Session Manager\Memory Management" /v PagingFiles /t REG_MULTI_SZ /d "C:\pagefile.sys 4096 6144" /f >> %L% 2>&1
echo pagefile reg rc=%errorlevel% >> %L%
reg add "HKLM\SYSTEM\CurrentControlSet\Enum\ACPI\SYNA3908\2&daba3ff&0" /v LowerFilters /t REG_MULTI_SZ /d vhf /f >> %L% 2>&1
echo lowerfilters reg rc=%errorlevel% >> %L%
echo ==== end >> %L%
