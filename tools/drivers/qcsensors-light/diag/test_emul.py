import struct,sys; sys.path.insert(0,sys.argv[2])
from unicorn import *; from unicorn.arm64_const import *
b=open(sys.argv[1],'rb').read(); pe=struct.unpack_from('<I',b,0x3c)[0]; n=struct.unpack_from('<H',b,pe+6)[0]; osz=struct.unpack_from('<H',b,pe+20)[0]
u=Uc(UC_ARCH_ARM64,UC_MODE_ARM); u.mem_map(0x180000000,0x200000); u.mem_map(0x10000,0x3000)
for i in range(n):
    _,vs,va,rs,ro=struct.unpack_from('<8sIIII',b,pe+24+osz+40*i); u.mem_write(0x180000000+va,b[ro:ro+min(rs,vs)])
for nm,vt,st in (('light on-change',0x18017e568,1),('prox on-change',0x18017ff48,1),('other streaming',0x18017e428,0),('light streaming',0x18017e568,0),('other single',0x18017eae8,2)):
    u.mem_write(0x10000,struct.pack('<Q',0x11000)); u.mem_write(0x10058,struct.pack('<Q',st)); u.mem_write(0x11000,struct.pack('<Q',vt)); u.reg_write(UC_ARM64_REG_X19,0x10000); pc=0x18009f7a8
    for _ in range(14):
        u.emu_start(pc,0,count=1); pc=u.reg_read(UC_ARM64_REG_PC)
        if pc in(0x18009f7d0,0x18009ffb8): break
    print(nm,'->','read attributes' if pc==0x18009f7d0 else 'skip' if pc==0x18009ffb8 else hex(pc))
