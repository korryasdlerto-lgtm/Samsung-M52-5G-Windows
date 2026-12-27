# qccamisp7280.sys: UBWC config for ICP = Samsung M52 values (fetch 0x7073, write 0x161cf), DDR channels = 8 (macrotile) for IFE too
import sys,struct,hashlib
src,dst=sys.argv[1:3]; d=bytearray(open(src,'rb').read())
assert hashlib.sha256(d).hexdigest().startswith('60869db54170593b'),'wrong input'
P=[(0x1400624c4,0xb9420fe8,0x52800108,'mov w8,#8'),(0x140068ff4,0x52800028,0x528000e8,'mov w8,#7'),(0x140069010,0x33140109,0x33140909,'bfi w9,w8,#12,#3'),
(0x1400690a4,0x52800028,0x52800168,'mov w8,#0xb'),(0x1400690c0,0x33100109,0x33130d09,'bfi w9,w8,#13,#4')]
for va,old,new,t in P:
    o=va-0x140062000+0x42800; assert struct.unpack_from('<I',d,o)[0]==old,hex(va); struct.pack_into('<I',d,o,new); print(hex(va),hex(o),t)
open(dst,'xb').write(d)
