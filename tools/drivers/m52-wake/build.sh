#!/bin/bash
# Build m52wake.sys (ARM64 WDM legacy kernel service) on Linux. Usage: build.sh <output folder>
set -eu
H="$(cd "$(dirname "$0")" && pwd)"; S="$H/src"; mkdir -p "$1"; O="$(cd "$1" && pwd)"
R="$H/toolchain/root/usr"; B="$R/lib/llvm-21/bin"; export LD_LIBRARY_PATH="$R/lib/x86_64-linux-gnu:$R/lib/llvm-21/lib"
WDK="$H/wdk/microsoft.windows.wdk.arm64/c"; SDK="$H/wdk/microsoft.windows.sdk.cpp/c"; V=10.0.26100.0
I=("$WDK/Include/$V/km/crt" "$WDK/Include/$V/km" "$WDK/Include/$V/shared" "$SDK/Include/$V/shared")
A=(); D=(); for d in "${I[@]}"; do [ -d "$d" ] || continue; D+=("$d"); A+=(-imsvc "$d"); done
python3 -I "$H/mkoverlay.py" "$O/overlay.json" "${D[@]}"
"$B/clang-cl" --target=aarch64-pc-windows-msvc -fmsc-version=1940 /nologo /c /kernel /X /O2 /Oi /GS /guard:cf /Gy /Zi /W4 /WX \
  -Xclang -ivfsoverlay -Xclang "$O/overlay.json" "${A[@]}" \
  /D_ARM64_ /DARM64 /D_WIN64 /DSTD_CALL /DNDEBUG /DDEPRECATE_DDK_FUNCTIONS=1 /DWIN32_LEAN_AND_MEAN=1 \
  /D_WIN32_WINNT=0x0A00 /DWINVER=0x0A00 /DWINNT=1 /DNTDDI_VERSION=0x0A00000B \
  -Wno-microsoft -Wno-pragma-pack -Wno-ignored-pragmas -Wno-unknown-pragmas "/Fo$O/m52wake.obj" -- "$S/m52wake.c"
"$B/lld-link" /nologo /machine:arm64 /driver /subsystem:native,10.0 /entry:DriverEntry /nodefaultlib /release /guard:cf /opt:ref /opt:icf \
  /debug "/pdb:$O/m52wake.pdb" /pdbaltpath:m52wake.pdb /section:INIT,erd /tsaware:no "/out:$O/m52wake.sys" "$O/m52wake.obj" \
  "/libpath:$WDK/Lib/$V/km/ARM64" ntoskrnl.lib bufferoverflowfastfailk.lib
sha256sum "$O/m52wake.sys"
