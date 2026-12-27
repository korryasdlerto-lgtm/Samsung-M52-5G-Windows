@echo off
rem v5.cmd (2026-12-26, install image v1-v7): installs once what v1-v4 did not have: cameras, flash, calls, video encoder, sleep settings.
rem Started detached by install-main.cmd after the end of Setup/OOBE. Everything lies in C:\m52tcm\v5. Log: C:\m52tcm\v5.log
rem v5-done.flag = finished. At most three tries (v5-try1..3.flag). Safety switch from TWRP: an empty file C:\m52tcm\v5-off.flag = do nothing.
if exist C:\m52tcm\v5-done.flag exit /b 0
if exist C:\m52tcm\v5-off.flag exit /b 0
if not exist C:\m52tcm\tmp mkdir C:\m52tcm\tmp
rem only one copy at a time: the lock file stays open while :main runs
2>nul (
  9>C:\m52tcm\tmp\v5.lock (call :main 2>&1)
) || exit /b 0
exit /b 0

:main
set D=C:\m52tcm\v5
set L=C:\m52tcm\v5.log
set TEMP=C:\m52tcm\tmp
set TMP=C:\m52tcm\tmp
set BAD=0
if exist C:\m52tcm\v5-try3.flag (
  echo three tries failed, nothing more is done %date% %time% >> %L%
  exit /b 0
)
if exist C:\m52tcm\v5-try2.flag (echo try> C:\m52tcm\v5-try3.flag) else if exist C:\m52tcm\v5-try1.flag (echo try> C:\m52tcm\v5-try2.flag) else (echo try> C:\m52tcm\v5-try1.flag)
echo ==== v5.cmd start %date% %time% >> %L%
rem no driver installs in the first minutes after the boot
ping -n 181 127.0.0.1 >nul
set /a N=0
:gpuwait
if exist C:\m52tcm\gpu-done.flag goto gpuok
if exist C:\m52tcm\gpu-off.flag goto gpuok
set /a N+=1
if %N% GEQ 60 goto gpuno
ping -n 21 127.0.0.1 >nul
goto gpuwait
:gpuno
echo GPU driver not finished, next try after a reboot >> %L%
exit /b 0
:gpuok
echo gpu wait %N% x 20 s, drivers start %time% >> %L%

rem --- files first: the drivers below point to them ---
if not exist C:\m52phone\cam\m52 mkdir C:\m52phone\cam\m52
if not exist C:\m52phone\cam\macro mkdir C:\m52phone\cam\macro
if not exist C:\m52phone\cam\camera3 mkdir C:\m52phone\cam\camera3
if not exist "C:\Program Files\m52phone" mkdir "C:\Program Files\m52phone"
if not exist "C:\Program Files\m52enc" mkdir "C:\Program Files\m52enc"
call :cp "%D%\cam\m52\*" C:\m52phone\cam\m52
call :cp "%D%\cam\macro\*" C:\m52phone\cam\macro
call :cp "%D%\cam\camera3\*" C:\m52phone\cam\camera3
call :cp "%D%\app\m52phone.exe" "C:\Program Files\m52phone"
call :cp "%D%\app\m52phone-ui.exe" "C:\Program Files\m52phone"
call :cp "%D%\app\m52wake.exe" "C:\Program Files\m52phone"
call :cp "%D%\app\m52torch.exe" "C:\Program Files\m52phone"
call :cp "%D%\app\qcvidenc-h264-scen.dll" "C:\Program Files\m52enc"
call :cp "%D%\app\m52wake.sys" C:\Windows\System32\drivers

rem --- extension packages are only added first, so that every device starts with its files at once ---
for %%P in (qccamplatform_ext7280 qccammipicsi_ext7280 qccamjpege_ext7280 qccamisp_ext7280 m52avsaux qccamavs7280) do call :add %%P
for %%P in (m52s2mpb03 qccamplatform7280 qccammipicsi7280 qccamjpege7280 qccamisp7280 qccamfrontsensor7280 qccamrearsensor7280 qccamauxsensor7280 m52flash) do call :inst %%P
for %%P in (qccamplatform_ext7280 qccammipicsi_ext7280 qccamjpege_ext7280 qccamisp_ext7280 qccamavs7280 m52avsaux) do call :inst %%P

rem --- registry ---
set R=HKLM\SYSTEM\CurrentControlSet\Services
call :dw %R%\m52s2mpb03\Parameters CamPower 1
call :dw %R%\m52s2mpb03\Parameters CamPowerFront 1
call :dw %R%\m52s2mpb03\Parameters CamPowerMain 1
call :dw %R%\m52s2mpb03\Parameters CamPowerMacro 0
call :dw %R%\SM5714Pmic\Parameters OtgEnable 1
call :dw %R%\SM5714Pmic\Parameters AfcEnable 1
reg import %D%\audio.reg >> %L% 2>&1 || set BAD=1
rem video encoder for 4K recording (the GPU package points to its own library)
reg add "HKLM\SOFTWARE\Classes\CLSID\{7790EE16-08E3-426d-AADA-F96774308EA1}\InprocServer32" /ve /t REG_EXPAND_SZ /d "C:\Program Files\m52enc\qcvidenc-h264-scen.dll" /f >> %L% 2>&1 || set BAD=1

rem --- calls and SMS ---
sc query m52wake >nul 2>&1 || sc create m52wake type= kernel start= demand error= normal binPath= System32\drivers\m52wake.sys DisplayName= "m52 wake screen" >> %L% 2>&1 || set BAD=1
sc query m52phone >nul 2>&1 || sc create m52phone start= auto binPath= "\"C:\Program Files\m52phone\m52phone.exe\"" DisplayName= "M52 Phone" >> %L% 2>&1 || set BAD=1
sc description m52phone "Calls and SMS of the Galaxy M52 without RIL (QMI), voice path of m52audio" >> %L% 2>&1
sc failure m52phone reset= 86400 actions= restart/5000/restart/5000/restart/5000 >> %L% 2>&1
reg add "HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\Run" /v m52phone-ui /t REG_SZ /d "\"C:\Program Files\m52phone\m52phone-ui.exe\" --background" /f >> %L% 2>&1 || set BAD=1

rem --- sleep: Modern Standby on, no password after sleep, network in sleep ---
reg delete "HKLM\SYSTEM\CurrentControlSet\Control\Power" /v PlatformAoAcOverride /f >> %L% 2>&1
powercfg /setacvalueindex SCHEME_CURRENT SUB_NONE CONSOLELOCK 0 >> %L% 2>&1
powercfg /setdcvalueindex SCHEME_CURRENT SUB_NONE CONSOLELOCK 0 >> %L% 2>&1
powercfg /setacvalueindex SCHEME_CURRENT SUB_NONE f15576e8-98b7-4186-b944-eafa664402d9 1 >> %L% 2>&1
powercfg /setdcvalueindex SCHEME_CURRENT SUB_NONE f15576e8-98b7-4186-b944-eafa664402d9 1 >> %L% 2>&1
powercfg /setdcvalueindex SCHEME_CURRENT 8619b916-e004-4dd8-9b66-dae86f806698 9fe527be-1b70-48da-930d-7bcf17b44990 100 >> %L% 2>&1
powercfg /setdcvalueindex SCHEME_CURRENT 8619b916-e004-4dd8-9b66-dae86f806698 468fe7e5-1158-46ec-88bc-5b96c9e44fd0 0 >> %L% 2>&1
powercfg /setdcvalueindex SCHEME_CURRENT 8619b916-e004-4dd8-9b66-dae86f806698 60c07fe1-0556-45cf-9903-d56e32210242 86400 >> %L% 2>&1
powercfg /setactive SCHEME_CURRENT >> %L% 2>&1

rem --- shortcuts and the default speaker: not needed for work, so no error if they fail ---
powershell -NoProfile -ExecutionPolicy Bypass -File %D%\shortcuts.ps1 >> %L% 2>&1
reg add "HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\RunOnce" /v m52audio-default /t REG_SZ /d "powershell.exe -NoProfile -WindowStyle Hidden -ExecutionPolicy Bypass -File C:\m52tcm\v5\audio-default-v5.ps1" /f >> %L% 2>&1

pnputil /enum-devices /problem >> %L% 2>&1
echo ==== v5.cmd end BAD=%BAD% %date% %time% >> %L%
if not "%BAD%"=="0" exit /b 0
echo ok> C:\m52tcm\v5-done.flag
cmd /c %D%\reboot.cmd
exit /b 0

:add
pnputil /add-driver %D%\drv\%1\%1.inf >> %L% 2>&1
call :rc add %1 %errorlevel%
exit /b 0
:inst
pnputil /add-driver %D%\drv\%1\%1.inf /install >> %L% 2>&1
call :rc install %1 %errorlevel%
exit /b 0
:rc
echo %1 %2 rc=%3 %time% >> %L%
if "%3"=="0" exit /b 0
if "%3"=="259" exit /b 0
if "%3"=="3010" exit /b 0
set BAD=1
exit /b 0
:cp
copy /y %1 %2 >> %L% 2>&1 || set BAD=1
exit /b 0
:dw
reg add %1 /v %2 /t REG_DWORD /d %3 /f >> %L% 2>&1 || set BAD=1
exit /b 0
