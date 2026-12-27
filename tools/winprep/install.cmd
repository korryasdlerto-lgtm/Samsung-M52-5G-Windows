@echo off
setlocal enabledelayedexpansion
rem M52XQ Windows image preparation, runs inside Windows PE (QEMU aarch64). %1 = drive of this FAT disk.
set DATA=%1
set LOG=%DATA%\m52\install.log
echo [%date% %time%] start > %LOG%
for %%d in (C D E F G H I J K L M N O P Q R T U V Y Z) do if exist %%d:\sources\install.wim set ISO=%%d:
echo ISO=%ISO% DATA=%DATA% >> %LOG%
rem target disk = the only ~82 GB disk, the unit is localized ("82 GB" / Russian), so only the number is matched (4096-byte sectors, the size of the phone partitions esp + win)
set TD=
for /f "tokens=2" %%a in ('echo list disk ^| diskpart ^| find " 82 "') do set TD=%%a
echo list disk | diskpart >> %LOG%
echo target disk=%TD% >> %LOG%
if "%TD%"=="" goto fail
(echo select disk %TD%& echo clean& echo convert gpt& echo create partition efi size=512& echo format quick fs=fat32 label=System& echo assign letter=S& echo create partition primary size=83255& echo format quick fs=ntfs label=Windows& echo assign letter=W& echo list volume) > X:\dp.txt
diskpart /s X:\dp.txt >> %LOG% 2>&1
if not exist W:\ goto fail
dism /get-imageinfo /imagefile:%ISO%\sources\install.wim >> %LOG% 2>&1
rem edition index: "Windows 11 Pro" from dism /get-imageinfo (m52\index.txt overrides: the labels are localized, prepare-and-run.sh always writes it)
set IDX=
set CUR=
for /f "tokens=1,* delims=:" %%a in ('dism /get-imageinfo /imagefile:%ISO%\sources\install.wim') do (
  set K=%%a
  set V=%%b
  if "!K:~0,5!"=="Index" set CUR=!V: =!
  if "!K:~0,4!"=="Name" if "!V!"==" Windows 11 Pro" set IDX=!CUR!
)
if exist %DATA%\m52\index.txt set /p IDX=<%DATA%\m52\index.txt
if "%IDX%"=="" goto fail
echo [%date% %time%] apply index %IDX% >> %LOG%
dism /apply-image /imagefile:%ISO%\sources\install.wim /index:%IDX% /applydir:W:\ >> %LOG% 2>&1
if errorlevel 1 goto fail
echo [%date% %time%] bcdboot >> %LOG%
bcdboot W:\Windows /s S: /f UEFI >> %LOG% 2>&1
rem the partitions are copied to the phone later (other disk / partition GUIDs): boot manager finds Windows by path, not by GUID
bcdedit /store S:\EFI\Microsoft\Boot\BCD /set {bootmgr} device boot >> %LOG% 2>&1
bcdedit /store S:\EFI\Microsoft\Boot\BCD /set {default} device locate=\Windows\system32\winload.efi >> %LOG% 2>&1
bcdedit /store S:\EFI\Microsoft\Boot\BCD /set {default} osdevice locate=\Windows >> %LOG% 2>&1
bcdedit /store S:\EFI\Microsoft\Boot\BCD /enum all >> %LOG% 2>&1
echo [%date% %time%] drivers >> %LOG%
%DATA%\drivers\tools\DriverUpdater\ARM64\DriverUpdater.exe -r %DATA%\drivers -d %DATA%\drivers\definitions\Desktop\ARM64\Internal\a52sxq.xml -p W: >> %LOG% 2>&1
echo DriverUpdater exit %errorlevel% >> %LOG%
echo [%date% %time%] done OK >> %LOG%
copy %LOG% S:\m52-install.log
wpeutil shutdown
goto :eof
:fail
echo [%date% %time%] FAILED >> %LOG%
wpeutil shutdown
