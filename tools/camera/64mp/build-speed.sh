#!/bin/bash
# build-speed.sh <out dir> ; uses the clang toolchain of otg-driver-20261210 and the Windows SDK headers of afc-driver-20261213
set -eu
H="$(cd "$(dirname "$0")" && pwd)"; mkdir -p "$1"; O="$(cd "$1" && pwd)"; R="$H/../otg-driver-20261210/toolchain/root/usr"; B="$R/lib/llvm-21/bin"; export LD_LIBRARY_PATH="$R/lib/x86_64-linux-gnu:$R/lib/llvm-21/lib"
WDK="$H/../otg-driver-20261210/wdk/microsoft.windows.wdk.arm64/c"; SDK="$H/../afc-driver-20261213/wdk/microsoft.windows.sdk.cpp/c"; V=10.0.26100.0
I=("$WDK/Include/$V/km/crt" "$SDK/Include/$V/um" "$SDK/Include/$V/shared" "$WDK/Include/$V/shared" "$SDK/Include/$V/ucrt" "$SDK/Include/$V/winrt"); A=(); D=()
for d in "${I[@]}"; do [ -d "$d" ] || continue; D+=("$d"); A+=(-imsvc "$d"); done
python3 -I "$H/../phone-app-20261213/src/mkoverlay.py" "$O/overlay.json" "${D[@]}"
L=(); for d in "$H"/lib-speed/*.def; do n=$(basename "$d" .def); "$B/llvm-dlltool" -m arm64 -d "$d" -l "$O/$n.lib"; L+=("$O/$n.lib"); done
"$B/clang-cl" --target=aarch64-pc-windows-msvc -fmsc-version=1940 /nologo /c /O2 /GS- /clang:-ffixed-x18 /W3 /Zl -fno-builtin -Xclang -ivfsoverlay -Xclang "$O/overlay.json" "${A[@]}" /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /D_WIN32_WINNT=0x0A00 /DNTDDI_VERSION=0x0A00000B -Wno-microsoft -Wno-pragma-pack -Wno-ignored-pragmas -Wno-unknown-pragmas "/Fo$O/test64-speed.obj" -- "$H/test64-speed.c"
"$B/lld-link" /nologo /machine:arm64 /subsystem:console /entry:mainCRTStartup /nodefaultlib /release /opt:ref /guard:no /stack:1048576,65536 "/out:$O/test64-speed.exe" "$O/test64-speed.obj" "${L[@]}"
sha256sum "$O/test64-speed.exe"; "$B/llvm-readobj" --coff-imports "$O/test64-speed.exe" | grep -E "Name:|Symbol:" | sed 's/^ *//' | paste -sd' '
