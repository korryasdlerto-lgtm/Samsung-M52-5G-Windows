# Ручная сборка m52tcm.sys для ARM64 без MSBuild и без расширения WDK для Visual Studio.
# Нужны: VS 2022 с "MSVC v143 ARM64 build tools" и WDK 10.0.26100 (заголовки и библиотеки).
# Запуск: powershell -ExecutionPolicy Bypass -File build-manual.ps1
param([string]$Out = "$PSScriptRoot\out", [string]$Kmdf = '1.15')
$ErrorActionPreference = 'Stop'

$vs   = 'C:\Program Files\Microsoft Visual Studio\2022\Community'
$msvc = (Get-ChildItem "$vs\VC\Tools\MSVC" -Directory | Sort-Object Name | Select-Object -Last 1).FullName
$cl   = "$msvc\bin\Hostx64\arm64\cl.exe"
$link = "$msvc\bin\Hostx64\arm64\link.exe"
$kits = "${env:ProgramFiles(x86)}\Windows Kits\10"
$ver  = '10.0.26100.0'
foreach ($p in $cl, $link, "$kits\Include\$ver\km\ntddk.h", "$kits\Include\wdf\kmdf\$Kmdf\wdf.h", "$kits\Lib\$ver\km\arm64\vhfkm.lib") {
    if (-not (Test-Path $p)) { throw "Не найдено: $p" }
}
New-Item -ItemType Directory -Force $Out | Out-Null

$inc = @("$kits\Include\$ver\km", "$kits\Include\$ver\shared", "$kits\Include\$ver\km\crt", "$kits\Include\wdf\kmdf\$Kmdf")
$defs = '_ARM64_', 'ARM64', '_WIN64', '_USE_DECLSPECS_FOR_SAL=1', 'STD_CALL', 'DEPRECATE_DDK_FUNCTIONS=1', 'MSC_NOOPT',
        '_WIN32_WINNT=0x0A00', 'WINVER=0x0A00', 'WINNT=1', 'NTDDI_VERSION=0x0A00000B', 'WIN32_LEAN_AND_MEAN=1',
        'POOL_NX_OPTIN=1', "KMDF_VERSION_MAJOR=$($Kmdf.Split('.')[0])", "KMDF_VERSION_MINOR=$($Kmdf.Split('.')[1])", 'NDEBUG'
$clArgs = @('/c', '/nologo', '/W3', '/O2', '/Oi', '/Zi', '/kernel', '/GS-', '/Gy', '/Zp8', '/Zc:wchar_t', '/Zc:forScope', '/Zc:inline',
            '/X', "/Fo$Out\m52tcm.obj", "/Fd$Out\m52tcm.pdb") +
           ($inc | ForEach-Object { "/I$_" }) + ($defs | ForEach-Object { "/D$_" }) + "$PSScriptRoot\m52tcm.c"
Write-Host "== cl.exe (ARM64)"
& $cl @clArgs
if ($LASTEXITCODE -ne 0) { throw "Компиляция не удалась (код $LASTEXITCODE)" }

$libdirs = "$kits\Lib\$ver\km\arm64", "$kits\Lib\wdf\kmdf\arm64\$Kmdf"
$linkArgs = @('/NOLOGO', "/OUT:$Out\m52tcm.sys", '/INCREMENTAL:NO', '/MANIFEST:NO', '/DEBUG', "/PDB:$Out\m52tcm.sys.pdb",
              '/DRIVER', '/SUBSYSTEM:NATIVE,10.00', '/ENTRY:FxDriverEntry', '/MACHINE:ARM64', '/KERNEL', '/NODEFAULTLIB',
              '/MERGE:_TEXT=.text;_PAGE=PAGE', '/SECTION:INIT,d', '/OPT:REF', '/OPT:ICF', '/RELEASE', '/VERSION:10.0',
              '/OSVERSION:10.0', '/NXCOMPAT', '/DYNAMICBASE', '/IGNORE:4198,4010,4037,4039,4065,4070,4078,4087,4089,4221,4108,4088,4218,4235') +
             ($libdirs | ForEach-Object { "/LIBPATH:$_" }) +
             @("$Out\m52tcm.obj", 'ntoskrnl.lib', 'hal.lib', 'wmilib.lib', 'BufferOverflowFastFailK.lib', 'ntstrsafe.lib',
               'libcntpr.lib', 'vhfkm.lib', 'WdfLdr.lib', 'WdfDriverEntry.lib')
Write-Host "== link.exe (ARM64)"
& $link @linkArgs
if ($LASTEXITCODE -ne 0) { throw "Линковка не удалась (код $LASTEXITCODE)" }

Copy-Item "$PSScriptRoot\m52tcm.inf" $Out -Force
Write-Host "`nГотово: $Out\m52tcm.sys ($((Get-Item "$Out\m52tcm.sys").Length) байт)"
