#!/bin/sh
# M52 Windows port: prepare the Windows partition images on a Linux PC, without Windows.
# Runs inside the Docker image m52-winprep:1 (tools/docker/Dockerfile.winprep), the work folder mounted at /work:
#
#   docker run --rm -v $PWD:/work -w /work m52-winprep:1 sh Samsung-M52-5G-Guides/tools/winprep/prepare-and-run.sh \
#       iso/<Windows 11 ARM64>.iso ref-a52s/drivers/A52sxq-Drivers winprep-out
#
# 1. Windows PE files of the ISO (efi/, boot/, sources/boot.wim) + startnet.cmd that calls m52\install.cmd -> a FAT32 boot disk,
#    together with the driver package (DriverUpdater ARM64) and install.cmd;
# 2. QEMU aarch64 (AAVMF UEFI, TCG): boot disk on USB, the ISO as a USB CD-ROM (install.wim), the target disk as NVMe with
#    4096-byte sectors like the phone's UFS; Windows PE partitions it (ESP 512 MiB + NTFS 83255 MiB), applies Windows 11 Pro,
#    runs bcdboot (+ bcdedit locate) and DriverUpdater, then shuts down;
# 3. the ESP and the Windows partition are cut out of the target disk: esp.img (512 MiB) and win.img (83255 MiB, sparse).
set -e
ISO=$1; DRV=$2; OUT=$3
HERE=$(dirname "$0")
mkdir -p "$OUT"
W=$OUT/work; mkdir -p "$W"

echo "== 1. Windows PE files from $ISO"
rm -rf "$W/pe"; mkdir -p "$W/pe"
7z x -y -o"$W/pe" "$ISO" efi boot bootmgr bootmgr.efi sources/boot.wim > "$W/7z.log"
ls "$W/pe" "$W/pe/sources"
cp "$HERE/startnet.cmd" "$W/startnet.cmd"
# without winpeshl.ini image 2 (Windows Setup) starts setup.exe instead of startnet.cmd
printf '[LaunchApps]\r\n%%SYSTEMROOT%%\\System32\\cmd.exe, /c %%SYSTEMROOT%%\\System32\\startnet.cmd\r\n' > "$W/winpeshl.ini"
printf 'add %s /Windows/System32/startnet.cmd\nadd %s /Windows/System32/winpeshl.ini\n' "$W/startnet.cmd" "$W/winpeshl.ini" | wimupdate "$W/pe/sources/boot.wim" 2
wimlib-imagex info "$W/pe/sources/boot.wim" 2 | grep -E 'Name|Architecture|Build'

echo "== 2. FAT32 boot disk"
SIZE_MB=$(( $(du -sm "$W/pe" | cut -f1) + $(du -sm "$DRV" | cut -f1) + 512 ))
rm -f "$W/boot.img"; truncate -s $((SIZE_MB + 2))M "$W/boot.img"
# an MBR partition table is required: on a FAT "superfloppy" without one bootaa64.efi returns to the firmware without a message
parted -s "$W/boot.img" mklabel msdos mkpart primary fat32 1MiB 100% set 1 boot on
mkfs.vfat -F 32 -n M52WINPE --offset 2048 -h 2048 "$W/boot.img" $((SIZE_MB * 1024)) > /dev/null
export MTOOLS_SKIP_CHECK=1
B="$W/boot.img@@1M"
mcopy -s -i "$B" "$W/pe/"* ::/
mmd -i "$B" ::/m52 ::/drivers
mcopy -i "$B" "$HERE/install.cmd" ::/m52/install.cmd
# the edition index of "Windows 11 Pro" (wimlib reads the XML of install.wim; dism's labels are localized)
7z x -y -so "$ISO" sources/install.wim > "$W/install.wim"
IDX=$(wimlib-imagex info "$W/install.wim" | awk '/^Index:/{i=$2} /^Name:/{sub(/^Name: */,""); if ($0=="Windows 11 Pro") print i}' | head -1)
wimlib-imagex info "$W/install.wim" | grep -E '^(Index|Name):'
rm -f "$W/install.wim"
[ -n "$IDX" ] || { echo "no Windows 11 Pro in install.wim"; exit 1; }
echo "Windows 11 Pro = index $IDX"; printf '%s\r\n' "$IDX" > "$W/index.txt"
mcopy -i "$B" "$W/index.txt" ::/m52/index.txt
mcopy -s -i "$B" "$DRV/"* ::/drivers/
mdir -i "$B" ::/ ::/m52

echo "== 3. target disk (sparse, 84000 MiB, 4096-byte sectors in QEMU)"
rm -f "$W/target.img"; truncate -s 84000M "$W/target.img"
cp /usr/share/AAVMF/AAVMF_VARS.fd "$W/vars.fd"

echo "== 4. QEMU $(date)"
rm -f "$W/mon.sock"; timeout 10h qemu-system-aarch64 -M virt,gic-version=3 -cpu cortex-a76 -smp 8 -m 4096 \
  -drive if=pflash,format=raw,readonly=on,file=/usr/share/AAVMF/AAVMF_CODE.no-secboot.fd \
  -drive if=pflash,format=raw,file="$W/vars.fd" \
  -nic none -device ramfb -device qemu-xhci -device usb-kbd \
  -drive if=none,id=boot,format=raw,file="$W/boot.img" -device usb-storage,drive=boot,bootindex=0 \
  -drive if=none,id=cd,format=raw,media=cdrom,readonly=on,file="$ISO" -device usb-bot,id=ub -device scsi-cd,bus=ub.0,drive=cd \
  -drive if=none,id=t,format=raw,cache=unsafe,file="$W/target.img" -device nvme,drive=t,serial=m52win,logical_block_size=4096,physical_block_size=4096 \
  -display none -no-reboot -monitor unix:"$W/mon.sock",server,nowait -serial file:"$W/serial.log" || echo "qemu exit $?"
echo "== QEMU ended $(date)"

echo "== 5. install log"
mcopy -o -i "$B" ::/m52/install.log "$OUT/install.log" && tail -20 "$OUT/install.log" || echo "no install.log"

echo "== 6. cut the partitions out"
python3 "$HERE/cut-partitions.py" "$W/target.img" "$OUT"
ls -ls "$OUT"
