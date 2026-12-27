#!/bin/bash
# Sensor modules of S5KGW3 with the 64 MP mode. Usage: build-module.sh <empty work dir> <truly_imx476 V2 module> <Samsung V3 s5kgw3 module>
# First rebuilds the installed v5 with the original scripts and stops if it is not byte-identical.
set -eu
K="$(cd "$(dirname "$0")" && pwd)"; M="$K/.."; W="$(cd "$1" && pwd)"; T="$M/camera-sensor-20261214/tools"; A="$2"; V="$3"; cd "$W"
one(){ # maker, tag, final module name, fps
  d="$W/$2"; mkdir "$d"; python3 "$1" "$T" "$A" "$V" "$d/1.bin" ${4:-} | grep '^cfa'
  python3 "$M/camera-main-20261219/add-actuator.py" "$T" "$d/1.bin" "$V" "$d/com.qti.sensormodule.m52_s5kgw3v2.bin" >/dev/null
  python3 "$M/camera-rear-20261219/patch-initcode.py" "$T" "$d/com.qti.sensormodule.m52_s5kgw3v2.bin" "$M/camera-main-20261219/files/SCFG_REAR_M52_S5KGW3_AF.bin" 265 "$d/com.qti.sensormodule.m52_s5kgw3v4.bin" "$d/scfg4.bin"
  python3 "$M/flash-20261221/module/add-flash.py" "$T" "$d/com.qti.sensormodule.m52_s5kgw3v4.bin" "$V" "$d/$3" >/dev/null; }
one "$M/camera-main-20261219/make-s5kgw3.py" ref com.qti.sensormodule.m52_s5kgw3v5.bin
cmp ref/com.qti.sensormodule.m52_s5kgw3v5.bin "$M/flash-20261221/module/com.qti.sensormodule.m52_s5kgw3v5.bin"; echo "v5 rebuilt: identical"
one "$K/make-s5kgw3-64mp.py" real com.qti.sensormodule.m52_s5kgw3v6.bin
one "$K/make-s5kgw3-64mp.py" f30 com.qti.sensormodule.m52_s5kgw3v7.bin 30
for p in real:6 f30:7; do n=${p#*:}; f=com.qti.sensormodule.m52_s5kgw3v$n.bin; cp -n "${p%:*}/$f" "$K/files/"
  sed "s/s5kgw3v5\.bin/s5kgw3v$n.bin/" "$M/flash-20261221/module/SCFG_REAR_M52_S5KGW3_FLASH.bin" > "$K/files/SCFG_REAR_M52_S5KGW3_64V$n.bin"; done
sha256sum "$K"/files/*s5kgw3* "$K"/files/SCFG*
