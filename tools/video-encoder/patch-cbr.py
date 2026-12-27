# patch-cbr.py in.dll out.dll : CQCVideoEncoderMft::setRateControlMode always stores mode 0 (CBR) and takes the CBR branch
import struct,sys,hashlib
d=bytearray(open(sys.argv[1],'rb').read()); assert hashlib.sha256(d).hexdigest().startswith('d6d45e9d8d75'),'other version'
pe=struct.unpack_from('<I',d,0x3c)[0]; n=struct.unpack_from('<H',d,pe+6)[0]; so=pe+24+struct.unpack_from('<H',d,pe+20)[0]
def off(rva):
    for i in range(n):
        vs,v,rs,r=struct.unpack_from('<IIII',d,so+40*i+8)
        if v<=rva<v+vs: return rva-v+r
for rva,old,new in ((0x259d8,0xB9007173,0xB900717F),(0x259f0,None,0xD503201F)):   # str w19 -> str wzr ; cbnz w19 -> nop
    o=off(rva); cur=struct.unpack_from('<I',d,o)[0]
    if old is None: assert cur&0xFF00001F==0x35000013,hex(cur)
    else: assert cur==old,hex(cur)
    struct.pack_into('<I',d,o,new); print(hex(rva),hex(cur),'->',hex(new))
c=pe+88; struct.pack_into('<I',d,c,0); s=0
b=bytes(d)+b'\0'*(len(d)&1)
for (w,) in struct.iter_unpack('<H',b): s+=w; s=(s&0xffff)+(s>>16)
struct.pack_into('<I',d,c,(s+len(d))&0xffffffff); open(sys.argv[2],'wb').write(d); print(hashlib.sha256(d).hexdigest())
