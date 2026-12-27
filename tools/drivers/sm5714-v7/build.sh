#!/bin/bash
# Build an ARM64 KMDF driver on Linux. Usage: build.sh <SM5714Pmic source folder> <output folder>
set -eu
H="$(cd "$(dirname "$0")" && pwd)"; S="$(cd "$1" && pwd)"; mkdir -p "$2"; O="$(cd "$2" && pwd)"
R="$H/toolchain/root/usr"; B="$R/lib/llvm-21/bin"; export LD_LIBRARY_PATH="$R/lib/x86_64-linux-gnu:$R/lib/llvm-21/lib"
WDK="$H/wdk/microsoft.windows.wdk.arm64/c"; SDK="$H/wdk/microsoft.windows.sdk.cpp/c"; V=10.0.26100.0; K=1.31
I=("$WDK/Include/$V/km/crt" "$WDK/Include/$V/km" "$WDK/Include/$V/shared" "$SDK/Include/$V/shared" "$WDK/Include/wdf/kmdf/$K")
A=(); D=(); for d in "${I[@]}"; do [ -d "$d" ] || continue; D+=("$d"); A+=(-imsvc "$d"); done
python3 -I "$H/mkoverlay.py" "$O/overlay.json" "${D[@]}"
OBJ=()
for f in Charger/charger.c Common/driver.c Common/spb.c Common/spbhelper.c TypeC/typec.c TypeC/otg_logic.c TypeC/afc_logic.c TypeC/torch_logic.c; do
  [ -f "$S/$f" ] || continue
  o="$O/$(basename "${f%.c}").obj"; OBJ+=("$o")
  "$B/clang-cl" --target=aarch64-pc-windows-msvc -fmsc-version=1940 /nologo /c /kernel /X /O2 /Oi /GS /guard:cf /Gy /Zi /W3 \
    -Xclang -ivfsoverlay -Xclang "$O/overlay.json" "${A[@]}" ${EXTRA:-} \
    /D_ARM64_ /DARM64 /D_WIN64 /DSTD_CALL /DNDEBUG /DDEPRECATE_DDK_FUNCTIONS=1 /DWIN32_LEAN_AND_MEAN=1 \
    /D_WIN32_WINNT=0x0A00 /DWINVER=0x0A00 /DWINNT=1 /DNTDDI_VERSION=0x0A00000B /DKMDF_VERSION_MAJOR=1 /DKMDF_VERSION_MINOR=31 \
    -Wno-microsoft -Wno-pragma-pack -Wno-ignored-pragmas -Wno-unknown-pragmas "/Fo$o" -- "$S/$f"
done
"$B/lld-link" /nologo /machine:arm64 /driver /subsystem:native,10.0 /entry:FxDriverEntry /nodefaultlib /release /guard:cf /opt:ref /opt:icf \
  /debug "/pdb:$O/SM5714Pmic.pdb" /pdbaltpath:SM5714Pmic.pdb /section:INIT,erd /section:.data,rw /tsaware:no "/out:$O/SM5714Pmic.sys" "${OBJ[@]}" \
  "/libpath:$WDK/Lib/$V/km/ARM64" "/libpath:$WDK/Lib/wdf/kmdf/ARM64/$K" wdfdriverentry.lib wdfldr.lib ntoskrnl.lib hal.lib wmilib.lib bufferoverflowfastfailk.lib ntstrsafe.lib
sha256sum "$O/SM5714Pmic.sys"
