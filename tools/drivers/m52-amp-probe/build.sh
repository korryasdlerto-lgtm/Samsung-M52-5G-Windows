#!/bin/bash
# Build m52amp.sys and acpitabl.dat on Linux. Usage: build.sh <folder with toolchain/ and wdk/ from sm5714-otg> <output folder>
set -eu
H="$(cd "$(dirname "$0")" && pwd)"; T="$(cd "$1" && pwd)"; mkdir -p "$2"; O="$(cd "$2" && pwd)"
R="$T/toolchain/root/usr"; B="$R/lib/llvm-21/bin"; export LD_LIBRARY_PATH="$R/lib/x86_64-linux-gnu:$R/lib/llvm-21/lib"
WDK="$T/wdk/microsoft.windows.wdk.arm64/c"; SDK="$T/wdk/microsoft.windows.sdk.cpp/c"; V=10.0.26100.0
A=(); D=(); for d in "$WDK/Include/$V/km/crt" "$WDK/Include/$V/km" "$WDK/Include/$V/shared" "$SDK/Include/$V/shared"; do [ -d "$d" ] || continue; D+=("$d"); A+=(-imsvc "$d"); done
python3 -I "$H/../sm5714-otg/mkoverlay.py" "$O/overlay.json" "${D[@]}"
"$B/clang-cl" --target=aarch64-pc-windows-msvc -fmsc-version=1940 /nologo /c /kernel /X /O2 /Oi /GS /guard:cf /Gy /Zi /W4 /WX \
  -Xclang -ivfsoverlay -Xclang "$O/overlay.json" "${A[@]}" /D_ARM64_ /DARM64 /D_WIN64 /DSTD_CALL /DNDEBUG /D_WIN32_WINNT=0x0A00 \
  /DWINVER=0x0A00 /DWINNT=1 /DNTDDI_VERSION=0x0A00000B -Wno-microsoft -Wno-pragma-pack -Wno-ignored-pragmas -Wno-unknown-pragmas "/Fo$O/m52amp.obj" -- "$H/m52amp.c"
"$B/lld-link" /nologo /machine:arm64 /driver /subsystem:native,10.0 /entry:GsDriverEntry /nodefaultlib /release /guard:cf /opt:ref /opt:icf \
  /debug "/pdb:$O/m52amp.pdb" /pdbaltpath:m52amp.pdb /section:INIT,erd /section:.data,rw /tsaware:no "/out:$O/m52amp.sys" "$O/m52amp.obj" \
  "/libpath:$WDK/Lib/$V/km/ARM64" ntoskrnl.lib hal.lib bufferoverflowfastfailk.lib
sha256sum "$O/m52amp.sys"
iasl -p "$O/acpitabl" "$H/m52amp.asl" | grep -E 'Error|Warn|Compil' || true; mv "$O/acpitabl.aml" "$O/acpitabl.dat"; sha256sum "$O/acpitabl.dat"
