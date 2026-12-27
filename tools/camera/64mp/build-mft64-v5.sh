#!/bin/bash
# usage: build-mft64-v5.sh <empty work dir>  -> mft64.bin (0x320 bytes for 0x180619810)
set -eu; K="$(cd "$(dirname "$0")" && pwd)"; cd "$1"
aarch64-linux-gnu-as -march=armv8.5-a -o mft64.o "$K/mft64-v5.s"
aarch64-linux-gnu-gcc -Os -ffreestanding -fno-stack-protector -fno-tree-vectorize -mgeneral-regs-only -mbranch-protection=none -fno-asynchronous-unwind-tables -c -o remo.o "$K/remo64-v2.c"
aarch64-linux-gnu-ld -Ttext=0x180619810 -o mft64.elf mft64.o remo.o \
 --defsym=GetPlaneVirtualAddr=0x18013f0f0 \
 --defsym=ret_fmt=0x180149704 --defsym=iat_Sleep=0x180b250d8 --defsym=last_rdi=0x18133ef00 --defsym=iat_CreateFileW=0x180b253e0 --defsym=iat_WriteFile=0x180b252b0 --defsym=iat_CloseHandle=0x180b25128 2>&1 | grep -v "warning: unrecog" || true
aarch64-linux-gnu-objcopy -O binary -j .text mft64.elf mft64.bin; aarch64-linux-gnu-nm mft64.elf | grep -E " (bin64|rdi64|remo64|cnt64|fmt64|remo|name)$"; n=$(stat -c %s mft64.bin); echo "code $n of 800 bytes"; [ $n -le 800 ]; truncate -s 800 mft64.bin
