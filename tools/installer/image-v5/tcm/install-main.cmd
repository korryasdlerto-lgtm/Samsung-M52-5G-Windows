@echo off
rem install-main.cmd v27 (2026-12-26, install image v1-v5): v26 without PlatformAoAcOverride (sleep works), and it starts C:\m52tcm\v5\v5.cmd (cameras, calls) detached.
rem install-main.cmd v26 (2026-12-12, install image v1-v3): the body of the former install.cmd v25, now started DETACHED by install.cmd v26
rem   (service m52tcminst = cmd.exe /c C:\m52tcm\install.cmd; the SCM kills it after 45 s, event 7009 - image v1-v2 log showed the script killed
rem   right after its first line, at the "reg query | find" Setup check, in both boots). Setup check now without pipes (reg query > file, findstr file).
rem   Touch is NOT started here any more in Setup: install.cmd v26 starts touch.cmd itself as its first command.
rem v25 (2026-12-12, install image v1-v2): the touch driver is installed by C:\m52tcm\touch.cmd (started detached), also DURING Windows Setup,
rem   as soon as the device-install phase is over, so OOBE works with touch. Everything else still waits for the end of Setup (v24).
rem v24 (2026-12-12, install image v1-v1): does NOTHING while Windows Setup/OOBE runs (HKLM\SYSTEM\Setup SystemSetupInProgress or OOBEInProgress = 1).
rem   Reason: image v4 ran this script during Setup (clock change, certutil) and Setup itself installed qcaucd7280 -> WHEA flood -> reboot -> "computer restarted unexpectedly".
rem   After OOBE: restart once via Start, then everything below runs as in v23. qcaucd is now blocked by device install policy in the image, so its Start=4 is only set if the service exists.
rem v23 (2026-12-12, new install image v4): one-time setup of a fresh image, then the same every-boot settings as v22.
rem   once: clock fix (RTC 2024 < test cert NotBefore), test certificates m52tcm + m52 Test Signing 2 into Root and TrustedPublisher,
rem   pnputil m52tcm (touch) and m52audio 1.2.0; GPU via gpu.cmd v15 (package with patched qcdxkm7280.sys v9 and its own catalog).
rem   every boot: QSM DHMSS key found by search (the Class instance number can differ from 0127), qcthermalmdm, Mobile*/RIL services off.
rem v22: qcipa is no longer disabled here (modem works with M52 MCFG files); Start is set once in the registry.
rem v21: default display scale 250 percent: every boot, before logon, each profile hive (C:\Users\*\NTUSER.DAT incl. Default) gets PerMonitorSettings\<monitor>\DpiValue=6 if it has no own value. Reason: unclean reboots lose HKCU changes (even a reg add over ssh was gone after reboot).
rem v20: + SSH over Wi-Fi: starts C:\m52tcm\ssh\install-ssh.cmd (once, until sshd runs) and C:\m52tcm\ssh\iplog.cmd (every boot, IP -> C:\m52tcm\ip.txt), both detached. Everything below is v19.
rem v19: DHMS (PIL SubsystemLoad + QSM DHMSS Diag MemClientInfo) moved 0x9C700000 -> 0x9D200000 so 0x9C700000-0x9CD00000 is free like on Linux (WPSS hash dest 0x9C700148); HypProtectionEnabled stays 0 (v18: ADSP boots with CDSP off, menu reboot no longer hangs). v18: PIL HypProtectionEnabled=0 test again (v17 trace: WPSS PAS_INIT metadata identical to Linux, still 0xFFCFFFBB; CDSP passes), CDSP image renamed .off offline. v17: layout like mainline M52 (ADSP 0x86700000+0x4800000, VENUS 0x8B200000, EVA moved to 0x9CD00000), PGCM back to 0x84700000+0x19500000 (= UEFI PIL Reserved), DoNotReturnMemoryToHLOS=1 (qcpil gave PGCM gaps to Windows -> 0x1A/0x1233 at 0x8AF00000). Also written offline into the SYSTEM hive with hivex. v16: M52 PIL layout = A52s layout with ADSP and PGCM shifted +0x2000000 (A52s pil_adsp_mem 0x84700000, M52 adsp 0x86700000; 0x84700000 is not accessible on M52): ADSP MemoryAddress 0x86700000, PGCM BaseAddress 0x86700000 Size 0x17500000, DHMS back to 0x9C700000. v15: PIL SubsystemLoad\DHMS moved 0x9C700000 -> 0x9D400000 so the PAS metadata buffer (first free PGCM address, was 0x9CD00000, rejected by M52 TZ with 0xFFCFFFBB) lands at 0x9C700000. v14: GPU install moved to gpu.cmd started detached (install.cmd runs as service m52tcminst and is killed by the SCM start timeout, right after the clock jump). v13: qcaucd disabled (0xCE bugcheck, its thread outlives the unloaded driver while ADSP is down); clock set with cmd date/time instead of PowerShell Set-Date (pnputil 0x800B0101 = test cert not yet valid at the RTC date 2024). v12: TEMP/TMP redirected for pnputil. v11: + Adreno GPU driver with a safety switch (gpu-off.flag). v10: PIL HypProtectionEnabled back to 1 (v9 test with 0 changed nothing). v8: disable qcipa (IPA hangs PnP surprise-removal). v7: delete M52Dump task (pnputil may hang on the PnP lock), disable sleep / Modern Standby / screen-off / hibernate (the PnP power-transition watchdog bugchecks 0x9F ~4 min after boot), shorter service kill timeout, keep v6 items.
set L=C:\m52tcm\install.log
echo ==== install-main v27 %date% %time% >> %L%
if not exist C:\m52tcm\tmp mkdir C:\m52tcm\tmp
reg query "HKLM\SYSTEM\Setup" /v SystemSetupInProgress > C:\m52tcm\tmp\m1.txt 2>&1
findstr /c:"0x1" C:\m52tcm\tmp\m1.txt >nul && goto insetup
reg query "HKLM\SYSTEM\Setup" /v OOBEInProgress > C:\m52tcm\tmp\m2.txt 2>&1
findstr /c:"0x1" C:\m52tcm\tmp\m2.txt >nul && goto insetup
echo setup check done %time%: Setup finished >> %L%
goto setupdone
:insetup
echo setup check done %time%: Windows Setup/OOBE in progress, the rest waits for the end of Setup (touch.cmd runs separately). >> %L%
echo ==== end >> %L%
exit /b 0
:setupdone
rem --- v23: one-time setup of the fresh image ---
if not exist C:\m52tcm\tmp mkdir C:\m52tcm\tmp
set TEMP=C:\m52tcm\tmp
set TMP=C:\m52tcm\tmp
if "%date:~-4%" LSS "2026" (
  date 12.12.2026 <nul >> %L% 2>&1
  time 12:00:00 <nul >> %L% 2>&1
  echo clock set: %date% %time% >> %L%
)
if exist C:\m52tcm\cert-done.flag goto certend
certutil -f -addstore Root C:\m52tcm\m52tcm-test.cer >> %L% 2>&1
certutil -f -addstore TrustedPublisher C:\m52tcm\m52tcm-test.cer >> %L% 2>&1
certutil -f -addstore Root C:\m52tcm\m52audio\m52-test.cer >> %L% 2>&1
certutil -f -addstore TrustedPublisher C:\m52tcm\m52audio\m52-test.cer >> %L% 2>&1
echo certs rc=%errorlevel% >> %L%
if "%errorlevel%"=="0" echo ok> C:\m52tcm\cert-done.flag
:certend
if not exist C:\m52tcm\tcm-done.flag start "m52touch" cmd /c C:\m52tcm\touch.cmd
if exist C:\m52tcm\audio-done.flag goto audioend
pnputil /add-driver C:\m52tcm\m52audio\m52audio.inf /install >> %L% 2>&1
set R=%errorlevel%
echo m52audio pnputil rc=%R% >> %L%
if "%R%"=="0" echo ok> C:\m52tcm\audio-done.flag
if "%R%"=="3010" echo ok> C:\m52tcm\audio-done.flag
:audioend
for %%S in (MobileNetworkingService RILAdaptation qcthermalmdm) do (
  reg query "HKLM\SYSTEM\CurrentControlSet\Services\%%S" >nul 2>&1 && reg add "HKLM\SYSTEM\CurrentControlSet\Services\%%S" /v Start /t REG_DWORD /d 4 /f >> %L% 2>&1
)
echo services off rc=%errorlevel% >> %L%
rem --- v21: default scale 250 percent per monitor (PerMonitorSettings DpiValue=6 steps above recommended 100), every boot,
rem only where the profile has no own value: a scale chosen in Settings and saved is kept. reg unload writes the hive to disk.
for /d %%U in (C:\Users\* C:\Users\Default) do if exist "%%U\NTUSER.DAT" (
  reg load HKU\M52DPI "%%U\NTUSER.DAT" >nul 2>&1
  if errorlevel 1 (echo dpi250 skip, hive in use: %%U >> %L%) else (
    for /f "tokens=7 delims=\" %%I in ('reg query "HKLM\SYSTEM\CurrentControlSet\Control\GraphicsDrivers\Configuration"') do (
      reg query "HKU\M52DPI\Control Panel\Desktop\PerMonitorSettings\%%I" /v DpiValue >nul 2>&1 || reg add "HKU\M52DPI\Control Panel\Desktop\PerMonitorSettings\%%I" /v DpiValue /t REG_DWORD /d 6 /f >nul 2>&1
    )
    reg query "HKU\M52DPI\Control Panel\Desktop\PerMonitorSettings" /s >> %L% 2>&1
    reg unload HKU\M52DPI >nul 2>&1
    echo dpi250 done %%U >> %L%
  )
)
reg add "HKLM\SYSTEM\CurrentControlSet\Control\Session Manager\Memory Management" /v PagingFiles /t REG_MULTI_SZ /d "C:\pagefile.sys 4096 6144" /f >> %L% 2>&1
reg add "HKLM\SYSTEM\CurrentControlSet\Enum\ACPI\SYNA3908\2&daba3ff&0" /v LowerFilters /t REG_MULTI_SZ /d vhf /f >> %L% 2>&1
echo basic regs rc=%errorlevel% >> %L%
rem --- no Modern Standby / hibernate / fast startup ---
rem 19.12 sleep: was: reg add "HKLM\SYSTEM\CurrentControlSet\Control\Power" /v PlatformAoAcOverride /t REG_DWORD /d 0 /f >> %L% 2>&1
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
reg query "HKLM\SYSTEM\CurrentControlSet\Services\qcaucd" /v Type >nul 2>&1 && reg add "HKLM\SYSTEM\CurrentControlSet\Services\qcaucd" /v Start /t REG_DWORD /d 4 /f >> %L% 2>&1
echo qcaucd disable rc=%errorlevel% >> %L%
reg add "HKLM\SYSTEM\CurrentControlSet\Enum\ACPI\QCOM06E0\2&daba3ff&0\Device Parameters\PilConfig" /v HypProtectionEnabled /t REG_DWORD /d 0 /f >> %L% 2>&1
echo pil hypprot=0 rc=%errorlevel% >> %L%
reg add "HKLM\SYSTEM\CurrentControlSet\Enum\ACPI\QCOM06E0\2&daba3ff&0\Device Parameters\SubsystemLoad\DHMS" /v MemoryAddress /t REG_DWORD /d 0x9D200000 /f >> %L% 2>&1
echo dhms 0x9D200000 rc=%errorlevel% >> %L%
for /f "delims=" %%K in ('reg query "HKLM\SYSTEM\CurrentControlSet\Control\Class\{4d36e97d-e325-11ce-bfc1-08002be10318}" /s /k /f DHMSS ^| findstr /i /e "DHMSS"') do reg add "%%K" /v MemClientInfo /t REG_MULTI_SZ /s # /d "Diag#{00000000-0000-0000-0000-000000000000}#0#0x9D200000#0x00600000" /f >> %L% 2>&1
echo qsm dhmss 0x9D200000 rc=%errorlevel% >> %L%
reg query "HKLM\SYSTEM\CurrentControlSet\Control\Class\{4d36e97d-e325-11ce-bfc1-08002be10318}" /s /f DHMSS >> %L% 2>&1
reg add "HKLM\SYSTEM\CurrentControlSet\Enum\ACPI\QCOM06E0\2&daba3ff&0\Device Parameters\SubsystemLoad\ADSP" /v MemoryAddress /t REG_DWORD /d 0x86700000 /f >> %L% 2>&1
echo adsp 0x86700000 rc=%errorlevel% >> %L%
reg add "HKLM\SYSTEM\CurrentControlSet\Enum\ACPI\QCOM06E0\2&daba3ff&0\Device Parameters\PGCM" /v BaseAddress /t REG_DWORD /d 0x84700000 /f >> %L% 2>&1
reg add "HKLM\SYSTEM\CurrentControlSet\Enum\ACPI\QCOM06E0\2&daba3ff&0\Device Parameters\PGCM" /v Size /t REG_DWORD /d 0x19500000 /f >> %L% 2>&1
echo pgcm 0x84700000+0x19500000 rc=%errorlevel% >> %L%
reg add "HKLM\SYSTEM\CurrentControlSet\Enum\ACPI\QCOM06E0\2&daba3ff&0\Device Parameters\PilConfig" /v DoNotReturnMemoryToHLOS /t REG_DWORD /d 1 /f >> %L% 2>&1
echo pil noreturn=1 rc=%errorlevel% >> %L%
reg add "HKLM\SYSTEM\CurrentControlSet\Enum\ACPI\QCOM06E0\2&daba3ff&0\Device Parameters\SubsystemLoad\VENUS" /v MemoryAddress /t REG_DWORD /d 0x8B200000 /f >> %L% 2>&1
reg add "HKLM\SYSTEM\CurrentControlSet\Enum\ACPI\QCOM06E0\2&daba3ff&0\Device Parameters\SubsystemLoad\EVA" /v MemoryAddress /t REG_DWORD /d 0x9CD00000 /f >> %L% 2>&1
echo venus 0x8B200000 eva 0x9CD00000 rc=%errorlevel% >> %L%
reg query "HKLM\SYSTEM\CurrentControlSet\Enum\ACPI\QCOM06E0\2&daba3ff&0\Device Parameters\PGCM" >> %L% 2>&1
reg query "HKLM\SYSTEM\CurrentControlSet\Enum\ACPI\QCOM06E0\2&daba3ff&0\Device Parameters\SubsystemLoad" /s >> %L% 2>&1
schtasks /delete /tn M52Dump /f >> %L% 2>&1
echo task delete rc=%errorlevel% >> %L%
rem --- v11: Adreno GPU driver qcdx7280 (A52s package 30.0.4056.4400), installed once from C:\m52tcm\gpu ---
rem Safety switch: if C:\m52tcm\gpu-off.flag exists (put there from TWRP after a black screen), the GPU driver is disabled
rem (service QCDX Start=4) and Windows falls back to Basic Render on the next boot.
if exist C:\m52tcm\gpu-off.flag goto gpuoff
if exist C:\m52tcm\gpu-done.flag goto gpuend
if not exist C:\m52tcm\gpu\qcdx7280.inf goto gpuend
echo gpu install launched (see gpu.log) %date% %time% >> %L%
start "m52gpu" cmd /c C:\m52tcm\gpu.cmd
goto gpuend
:gpuoff
reg add "HKLM\SYSTEM\CurrentControlSet\Services\QCDX" /v Start /t REG_DWORD /d 4 /f >> %L% 2>&1
echo gpu OFF by gpu-off.flag rc=%errorlevel% >> %L%
:gpuend
rem --- v20: SSH over Wi-Fi ---
if exist C:\m52tcm\ssh\iplog.cmd start "m52ip" cmd /c C:\m52tcm\ssh\iplog.cmd
if exist C:\m52tcm\ssh-done.flag goto sshend
if not exist C:\m52tcm\ssh\install-ssh.cmd goto sshend
echo ssh install launched (see ssh-install.log) %date% %time% >> %L%
start "m52ssh" cmd /c C:\m52tcm\ssh\install-ssh.cmd
:sshend
rem --- v27: cameras, flash, calls, sleep settings (once) ---
if exist C:\m52tcm\v5-done.flag goto v5end
if not exist C:\m52tcm\v5\v5.cmd goto v5end
echo v5 launched (see v5.log) %date% %time% >> %L%
start "m52v5" cmd /c C:\m52tcm\v5\v5.cmd
:v5end
echo ==== end >> %L%
exit /b 0
