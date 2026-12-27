#!/usr/bin/env python3
# qcSensors.dll v2, usage: patch_qcsensors.py <original> <output>
# 1) accept ambient_light with stream_type 1 (on-change), as Samsung's ADSP firmware reports it;
# 2) read rates, range and resolution for the light class too. Without them the minimum interval is 0 and SensorsCx rejects the sensor.
import hashlib,struct,sys
SRC='41fefa9c395fa9fd8284fccd09437085d40b204c5ff3c058d52eaf2f54a807ad'
b=bytearray(open(sys.argv[1],'rb').read()); h=hashlib.sha256(b).hexdigest()
if h!=SRC: sys.exit('unexpected input '+h)
pe=struct.unpack_from('<I',b,0x3c)[0]; n,=struct.unpack_from('<H',b,pe+6); osz,=struct.unpack_from('<H',b,pe+20); base,=struct.unpack_from('<Q',b,pe+48)
def off(v):
    for i in range(n):
        _,vs,va,rs,ro=struct.unpack_from('<8sIIII',b,pe+24+osz+40*i)
        if va<=v-base<va+rs: return v-base-va+ro
def put(va,old,new):
    o=off(va); cur=list(struct.unpack_from('<%dI'%len(old),b,o))
    if cur!=old: sys.exit('unexpected code at %x: %s'%(va,' '.join('%08x'%c for c in cur)))
    struct.pack_into('<%dI'%len(new),b,o,*new); print('patched %x, file offset %x, %d instructions'%(va,o,len(new)))
bcond=lambda pc,t,c: 0x54000000|(((t-pc)>>2)&0x7ffff)<<5|c
br=lambda pc,t: 0x14000000|((t-pc)>>2)&0x3ffffff
def adrp(pc,t,r): d=(t>>12)-(pc>>12); return 0x90000000|(d&3)<<29|((d>>2)&0x7ffff)<<5|r
ldr58=0xf9402e68                                    # ldr x8,[x19,#0x58] (stream type)
END=0x18009ffb8; BLOCK=0x18009f7d0; VT=0x18017e568  # VT: vtable of the light class
put(0x18001075c,[0xd2800008],[0xd2800028])          # mov x8,#0 -> mov x8,#1
P=0x18009f7b4
put(P,[ldr58,0xf100051f,bcond(P+8,END,0),ldr58,0xf100091f,bcond(P+20,END,0),br(P+24,END)],
 [0xf9400268,                                       # ldr x8,[x19]      sensor object
  0xf9400108,                                       # ldr x8,[x8]       its vtable
  adrp(P+8,VT,9),                                   # adrp x9,VT
  0x91000000|(VT&0xfff)<<10|9<<5|9,                 # add x9,x9,#lo12(VT)
  0xeb09011f,                                       # cmp x8,x9
  bcond(P+20,BLOCK,0),                              # b.eq BLOCK        light: read the attributes
  br(P+24,END)])                                    # b END             others: as before
open(sys.argv[2],'xb').write(b)
