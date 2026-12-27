#!/bin/bash
# Builds m52qmi.exe (ARM64, no C runtime) on Linux. Usage: build.sh <folder with toolchain/ and wdk/ (as for sm5714-otg)> <out>
set -eu
H="$(cd "$(dirname "$0")" && pwd)"; T="$(cd "$1" && pwd)"; mkdir -p "$2"; O="$(cd "$2" && pwd)"
R="$T/toolchain/root/usr"; B="$R/lib/llvm-21/bin"; export LD_LIBRARY_PATH="$R/lib/x86_64-linux-gnu:$R/lib/llvm-21/lib"
WDK="$T/wdk/microsoft.windows.wdk.arm64/c"; SDK="$T/wdk/microsoft.windows.sdk.cpp/c"; V=10.0.26100.0
I=("$WDK/Include/$V/km/crt" "$WDK/Include/$V/um" "$SDK/Include/$V/um" "$WDK/Include/$V/shared" "$SDK/Include/$V/shared" "$SDK/Include/$V/ucrt")
A=(); D=(); for d in "${I[@]}"; do [ -d "$d" ] || continue; D+=("$d"); A+=(-imsvc "$d"); done
python3 -I "$H/mkoverlay.py" "$O/overlay.json" "${D[@]}"
for d in kernel32 shell32 advapi32; do "$B/llvm-dlltool" -m arm64 -d "$H/$d.def" -l "$O/$d.lib"; done
"$B/clang-cl" --target=aarch64-pc-windows-msvc -fmsc-version=1940 /nologo /c /O2 /GS- /W4 /Zl -fno-builtin \
  -Xclang -ivfsoverlay -Xclang "$O/overlay.json" "${A[@]}" /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /D_WIN32_WINNT=0x0A00 \
  -Wno-microsoft -Wno-pragma-pack -Wno-ignored-pragmas -Wno-unknown-pragmas "/Fo$O/m52qmi.obj" -- "$H/m52qmi.c"
"$B/lld-link" /nologo /machine:arm64 /subsystem:console /entry:mainCRTStartup /nodefaultlib /release /opt:ref \
  "/out:$O/m52qmi.exe" "$O/m52qmi.obj" "$O/kernel32.lib" "$O/shell32.lib" "$O/advapi32.lib"
sha256sum "$O/m52qmi.exe"
