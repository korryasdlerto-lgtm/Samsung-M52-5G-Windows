#!/bin/bash
# Builds m52phone.exe (service) and m52phone-ui.exe (window), ARM64, no C runtime. Usage: build.sh <out> [<folder with toolchain/ and wdk/>]
set -eu
H="$(cd "$(dirname "$0")" && pwd)"; S="$H/src"; mkdir -p "$1"; O="$(cd "$1" && pwd)"; T="$(cd "${2:-$H}" && pwd)"
R="$T/toolchain/root/usr"; B="$R/lib/llvm-21/bin"; export LD_LIBRARY_PATH="$R/lib/x86_64-linux-gnu:$R/lib/llvm-21/lib"
WDK="$T/wdk/microsoft.windows.wdk.arm64/c"; SDK="$T/wdk/microsoft.windows.sdk.cpp/c"; V=10.0.26100.0
I=("$WDK/Include/$V/km/crt" "$WDK/Include/$V/um" "$SDK/Include/$V/um" "$WDK/Include/$V/shared" "$SDK/Include/$V/shared" "$SDK/Include/$V/ucrt")
A=(); D=(); for d in "${I[@]}"; do [ -d "$d" ] || continue; D+=("$d"); A+=(-imsvc "$d"); done
python3 -I "$S/mkoverlay.py" "$O/overlay.json" "${D[@]}"
for d in kernel32 advapi32 user32 gdi32 winmm ole32 powrprof shell32; do "$B/llvm-dlltool" -m arm64 -d "$S/lib/$d.def" -l "$O/$d.lib"; done
cc() { "$B/clang-cl" --target=aarch64-pc-windows-msvc -fmsc-version=1940 /nologo /c /O2 /GS- /W4 /WX /Zl -fno-builtin \
  -Xclang -ivfsoverlay -Xclang "$O/overlay.json" "${A[@]}" /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /D_WIN32_WINNT=0x0A00 /DNTDDI_VERSION=0x0A00000B \
  -Wno-microsoft -Wno-pragma-pack -Wno-ignored-pragmas -Wno-unknown-pragmas -Wno-unused-function "/Fo$O/$1.obj" -- "$S/$1.c"; }
link() { "$B/lld-link" /nologo /machine:arm64 "/subsystem:$2" /entry:mainCRTStartup /nodefaultlib /release /opt:ref /guard:no "/out:$O/$1.exe" "$O/$1.obj" "${@:3}"; }
cc m52phone;    link m52phone console "$O/kernel32.lib" "$O/advapi32.lib" "$O/user32.lib"
cc m52phone-ui; link m52phone-ui windows "$O/kernel32.lib" "$O/user32.lib" "$O/gdi32.lib" "$O/winmm.lib" "$O/ole32.lib" "$O/shell32.lib"   # 1.5: + shell32 (icon of SIM 2)
cc m52torch;    link m52torch windows "$O/kernel32.lib" "$O/user32.lib" "$O/advapi32.lib"      # 1.3: Start menu "Фонарик"
cc m52wake;     link m52wake windows "$O/kernel32.lib" "$O/user32.lib" "$O/powrprof.lib"       # 1.3.4: screen on for a call (1.3.5: + powrprof)
sha256sum "$O"/*.exe
