# M52 Windows port: list the modules of the UEFI volume in xbl.elf (offset/size from the _FVH scan) and extract them
import sys, uefi_firmware
d = open("xbl.elf", "rb").read()
fv = d[0x9d000:0x9d000 + 2564096]
open("xbl-fv.bin", "wb").write(fv)
p = uefi_firmware.AutoParser(fv)
print("type", p.type())
f = p.parse()
f.showinfo("", 0)
f.dump("xbl-fv-dump")
