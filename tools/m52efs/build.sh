#!/bin/bash
# Builds m52efs.exe (ARM64, no C runtime) on Linux. Usage: build.sh <out> <folder with toolchain/ and wdk/>
set -eu
H="$(cd "$(dirname "$0")" && pwd)"; S="$H/src"; mkdir -p "$1"; O="$(cd "$1" && pwd)"; T="$(cd "$2" && pwd)"
R="$T/toolchain/root/usr"; B="$R/lib/llvm-21/bin"; export LD_LIBRARY_PATH="$R/lib/x86_64-linux-gnu:$R/lib/llvm-21/lib"
WDK="$T/wdk/microsoft.windows.wdk.arm64/c"; SDK="$T/wdk/microsoft.windows.sdk.cpp/c"; V=10.0.26100.0
I=("$WDK/Include/$V/km/crt" "$WDK/Include/$V/um" "$SDK/Include/$V/um" "$WDK/Include/$V/shared" "$SDK/Include/$V/shared" "$SDK/Include/$V/ucrt")
A=(); D=(); for d in "${I[@]}"; do [ -d "$d" ] || continue; D+=("$d"); A+=(-imsvc "$d"); done
python3 -I "$H/../m52phone/src/mkoverlay.py" "$O/overlay.json" "${D[@]}"
for d in kernel32 shell32 ws2_32; do "$B/llvm-dlltool" -m arm64 -d "$S/$d.def" -l "$O/$d.lib"; done
"$B/clang-cl" --target=aarch64-pc-windows-msvc -fmsc-version=1940 /nologo /c /O2 /GS- /W4 /WX /Zl -fno-builtin \
  -Xclang -ivfsoverlay -Xclang "$O/overlay.json" "${A[@]}" /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /D_WIN32_WINNT=0x0A00 \
  -Wno-microsoft -Wno-pragma-pack -Wno-ignored-pragmas -Wno-unknown-pragmas -Wno-unused-function "/Fo$O/m52efs.obj" -- "$S/m52efs.c"
"$B/lld-link" /nologo /machine:arm64 /subsystem:console /entry:mainCRTStartup /nodefaultlib /release /opt:ref \
  "/out:$O/m52efs.exe" "$O/m52efs.obj" "$O/kernel32.lib" "$O/shell32.lib" "$O/ws2_32.lib"
sha256sum "$O/m52efs.exe"
