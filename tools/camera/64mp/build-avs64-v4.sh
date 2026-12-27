#!/bin/bash
# usage: build-avs64-v4.sh <empty work dir>  -> avs64k.bin for 0x14009d100
set -eu; K="$(cd "$(dirname "$0")" && pwd)"; cd "$1"; P=aarch64-linux-gnu-
${P}as -march=armv8.2-a -o s.o "$K/avs64-v4.s"
${P}gcc -O2 -mgeneral-regs-only -fno-pic -fno-pie -ffixed-x18 -fno-builtin -ffreestanding -fno-stack-protector -mbranch-protection=none -fno-asynchronous-unwind-tables -Wall -c -o c.o "$K/avs64-v4.c"
${P}ld -Ttext=0x14009d100 -o avs64k.elf s.o c.o --defsym=orig=0x140006cf8 --defsym=logk=0x14001f798 --defsym=guid=0x140025470 --defsym=vt_cbuffer=0x14002ee20 --defsym=iat_irql=0x14002c008 --defsym=iat_alloc=0x14002c280 --defsym=iat_free=0x14002c2b8 2>&1 | grep -v "warning: unrecog" || true
${P}objcopy -O binary -j .text -j .rodata -j .rodata.str1.8 avs64k.elf avs64k.bin; ${P}objdump -h avs64k.elf | grep -A1 "^ *[0-9]"; stat -c 'code %s bytes' avs64k.bin
