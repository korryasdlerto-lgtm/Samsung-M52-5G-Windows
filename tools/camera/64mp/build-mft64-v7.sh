#!/bin/bash
# usage: build-mft64-v7.sh <empty work dir>  -> mft64.bin (0xdf0 bytes for 0x180619810)
set -eu; K="$(cd "$(dirname "$0")" && pwd)"; cd "$1"
aarch64-linux-gnu-as -march=armv8.5-a -o mft64.o "$K/mft64-v6.s"
aarch64-linux-gnu-gcc -O2 -fno-pic -fno-pie -ffixed-x18 -fno-builtin -ffreestanding -fno-stack-protector -fno-tree-vectorize -mbranch-protection=none -fno-asynchronous-unwind-tables -c -o remo.o "$K/remo64-v4.c"
aarch64-linux-gnu-ld -Ttext=0x180619810 -o mft64.elf mft64.o remo.o \
 --defsym=GetPlaneVirtualAddr=0x18013f0f0 \
 --defsym=ret_fmt=0x180149704 --defsym=iat_Sleep=0x180b250d8 --defsym=last_rdi=0x18133ef00 --defsym=pend=0x18133ef10 --defsym=job=0x18133ef20 --defsym=busy=0x18133ef50 --defsym=CSLSubmit=0x1800a23f0 --defsym=iat_VirtualAlloc=0x180b250e0 --defsym=iat_VirtualFree=0x180b25098 --defsym=iat_SetThreadAffinityMask=0x180b25570 --defsym=iat_CreateThread=0x180b25468 --defsym=iat_CreateFileW=0x180b253e0 --defsym=iat_WriteFile=0x180b252b0 --defsym=iat_CloseHandle=0x180b25128 2>&1 | grep -v "warning: unrecog" || true
aarch64-linux-gnu-objcopy -O binary -j .text -j .rodata mft64.elf mft64.bin; aarch64-linux-gnu-nm mft64.elf | grep -E " (bin64|rdi64|remo64|sub64|full64|cnt64|fmt64|thr|thread64|submit64)$"; n=$(stat -c %s mft64.bin); echo "code $n of 3568 bytes"; [ $n -le 3568 ]; truncate -s 3568 mft64.bin
