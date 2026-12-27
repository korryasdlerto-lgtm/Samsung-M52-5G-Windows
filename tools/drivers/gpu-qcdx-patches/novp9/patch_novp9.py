#!/usr/bin/env python3
"""qcdx11arm64xum7280.dll: не объявлять аппаратное декодирование VP9 (бит 8) и VP9 10 бит (бит 9).
tbz w8,#8|#9,L  ->  b L   в обеих копиях кода (ARM64 и ARM64EC)."""
import sys,struct,hashlib
src,dst=sys.argv[1:3]
d=bytearray(open(src,'rb').read())
assert hashlib.sha256(d).hexdigest().startswith('5c4e48c8'),'не тот исходный файл'
pe=struct.unpack_from('<I',d,0x3c)[0]; n=struct.unpack_from('<H',d,pe+6)[0]; so=pe+24+struct.unpack_from('<H',d,pe+20)[0]
base=struct.unpack_from('<Q',d,pe+24+24)[0]
secs=[struct.unpack_from('<IIII',d,so+40*i+8) for i in range(n)]
def off(va):
    r=va-base
    for vs,v,rs,raw in secs:
        if v<=r<v+rs: return raw+r-v
    raise SystemExit('нет адреса')
for va,bit,t in((0x180194cf0,8,0x180194d94),(0x180194e38,9,0x180194ed8),(0x1803ee280,8,0x1803ee32c),(0x1803ee3d4,9,0x1803ee47c)):
    o=off(va); old=struct.unpack_from('<I',d,o)[0]
    want=0x36000000|bit<<19|((t-va)>>2&0x3fff)<<5|8
    assert old==want,(hex(va),hex(old),hex(want))
    new=0x14000000|(t-va)>>2; struct.pack_into('<I',d,o,new)
    print(f'{va:#x} файл {o:#x}: {old:08x} -> {new:08x}')
c=pe+24+64; struct.pack_into('<I',d,c,0)
if len(d)%2: d.append(0)
s=sum(struct.unpack('<%dH'%(len(d)//2),d))
while s>>16: s=(s&0xffff)+(s>>16)
struct.pack_into('<I',d,c,s+len(d))
open(dst,'wb').write(d); print(hashlib.sha256(d).hexdigest())
