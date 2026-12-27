#!/bin/bash
# usage: build-mft64-v9.sh <empty work dir>  -> mft64.bin (0xdf0 bytes for 0x180619810)
set -eu; K="$(cd "$(dirname "$0")" && pwd)"; cd "$1"
aarch64-linux-gnu-as -march=armv8.5-a -o mft64.o "$K/mft64-v8.s"
aarch64-linux-gnu-ld -Ttext=0x180619810 -o mft64.elf mft64.o --defsym=ret_fmt=0x180149704
aarch64-linux-gnu-objcopy -O binary -j .text mft64.elf mft64.bin; aarch64-linux-gnu-nm mft64.elf | tee nm.txt; stat -c 'code %s bytes' mft64.bin; truncate -s 3568 mft64.bin
