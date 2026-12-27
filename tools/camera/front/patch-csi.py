# qccammipicsi7280.sys: accept CSIPHY index 4 (IMX616). The driver already creates 5 PHY contexts for chip 0x1E8; only these checks say "< 4".
# The status interrupt of PHY 4 is still not registered (the driver registers 0..3 only).
import sys,struct
src,dst=sys.argv[1:3]; d=bytearray(open(src,'rb').read())
for va,old,new,t in ((0x140002054,0x7100127f,0x7100167f,'open: cmp w19,#5'),(0x140002098,0x71000e7f,0x7100127f,'open: cmp w19,#4 (b.hi)'),(0x1400021a4,0x7100111f,0x7100151f,'start: cmp w8,#5')):
    o=va-0x140001000+0x400; assert struct.unpack_from('<I',d,o)[0]==old,hex(va); struct.pack_into('<I',d,o,new); print(hex(va),hex(o),t)
open(dst,'xb').write(d)
