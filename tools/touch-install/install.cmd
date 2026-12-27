@echo off
rem v2: runs as service m52tcminst (LocalSystem). Log: C:\m52tcm\install.log. Repeats at each boot until done.flag exists.
if exist C:\m52tcm\done.flag exit /b 0
set L=C:\m52tcm\install.log
echo ==== %date% %time% >> %L%
powershell -NoProfile -ExecutionPolicy Bypass -Command "Set-Date -Date '2026-12-03 12:00:00'" >> %L% 2>&1
echo clock now: %date% %time% >> %L%
certutil -addstore -f Root C:\m52tcm\m52tcm-test.cer >> %L% 2>&1
certutil -addstore -f TrustedPublisher C:\m52tcm\m52tcm-test.cer >> %L% 2>&1
pnputil /add-driver C:\m52tcm\m52tcm.inf /install >> %L% 2>&1
set RC=%errorlevel%
echo pnputil rc=%RC% >> %L%
pnputil /enum-devices /connected > C:\m52tcm\devices.txt 2>&1
findstr /i "SYNA3908 m52tcm" C:\m52tcm\devices.txt >> %L% 2>&1
if %RC%==0 echo ok> C:\m52tcm\done.flag
echo ==== end >> %L%
