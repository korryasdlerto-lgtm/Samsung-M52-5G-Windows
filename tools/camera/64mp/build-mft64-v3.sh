#!/bin/bash
# usage: build-mft64.sh <empty work dir>  -> mft64.bin (0x320 bytes for 0x180619810)
set -eu; K="$(cd "$(dirname "$0")" && pwd)"; cd "$1"
aarch64-linux-gnu-as -march=armv8.5-a -o mft64.o "$K/mft64-v3.s"
aarch64-linux-gnu-ld -Ttext=0x180619810 -o mft64.elf mft64.o \
 --defsym=GetRDIBuffer=0x18015d5d8 --defsym=GetPlaneSize=0x18013efe8 --defsym=GetPlaneVirtualAddr=0x18013f0f0 \
 --defsym=ret_fmt=0x180149704 --defsym=iat_CreateFileW=0x180b253e0 --defsym=iat_WriteFile=0x180b252b0 --defsym=iat_CloseHandle=0x180b25128 2>&1 | grep -v "warning: unrecog" || true
aarch64-linux-gnu-objcopy -O binary -j .text mft64.elf mft64.bin; aarch64-linux-gnu-nm mft64.elf | grep -E " (bin64|raw64|cnt64|fmt64|name)$"; stat -c %s mft64.bin
