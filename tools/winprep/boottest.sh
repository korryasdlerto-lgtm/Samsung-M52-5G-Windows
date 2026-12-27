#!/bin/sh
# boottest.sh <tag> <cpu> : boot the Windows PE disk with an MBR partition table, monitor socket for screendump
T=$1; CPU=$2; W=winprep-out/work; D=winprep-test
[ -f $D/bootmbr.img ] || { S=$(stat -c %s $W/boot.img); truncate -s $((S+2097152)) $D/bootmbr.img
  dd if=$W/boot.img of=$D/bootmbr.img bs=1M seek=1 conv=notrunc,sparse status=none
  python3 - $D/bootmbr.img $S <<'P'
import sys,struct
f=open(sys.argv[1],'r+b'); n=int(sys.argv[2])//512
f.seek(0x1BE); f.write(struct.pack('<B3sB3sII',0x80,b'\xfe\xff\xff',0x0c,b'\xfe\xff\xff',2048,n)); f.seek(440); f.write(b'M52X')
f.seek(510); f.write(b'\x55\xaa')
f.seek((1<<20)+0x1c); f.write(struct.pack('<I',2048))
P
}
cp /usr/share/AAVMF/AAVMF_VARS.fd $D/vars-$T.fd; rm -f $D/t-$T.img; truncate -s 84000M $D/t-$T.img; rm -f $D/mon-$T.sock
timeout 20m qemu-system-aarch64 -M virt,gic-version=3 -cpu $CPU -smp 4 -m 4096 \
 -drive if=pflash,format=raw,readonly=on,file=/usr/share/AAVMF/AAVMF_CODE.no-secboot.fd -drive if=pflash,format=raw,file=$D/vars-$T.fd \
 -nic none -device ramfb -device qemu-xhci -device usb-kbd \
 -drive if=none,id=boot,format=raw,file=$D/bootmbr.img,snapshot=on -device usb-storage,drive=boot,bootindex=0 \
 -drive if=none,id=cd,format=raw,media=cdrom,readonly=on,file=iso/Windows11_Client_arm64_ru-ru_26300_9457.iso -device usb-bot,id=ub -device scsi-cd,bus=ub.0,drive=cd \
 -drive if=none,id=t,format=raw,file=$D/t-$T.img -device nvme,drive=t,serial=m52win,logical_block_size=4096,physical_block_size=4096 \
 -display none -no-reboot -serial file:$D/serial-$T.log -monitor unix:$D/mon-$T.sock,server,nowait
echo qemu exit $?
