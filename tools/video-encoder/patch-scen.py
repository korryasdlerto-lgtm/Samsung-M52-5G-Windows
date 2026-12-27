# patch-scen.py in.dll out.dll : AVScenarioInfo 5 (CameraRecord) -> the internal value of scenario 0 (Unknown). Data tables only (native and ARM64EC copies), no code changes.
import struct,sys,hashlib
d=bytearray(open(sys.argv[1],'rb').read()); assert hashlib.sha256(d).hexdigest().startswith('d6d45e9d8d75'),'other version'
pe=struct.unpack_from('<I',d,0x3c)[0]; n=struct.unpack_from('<H',d,pe+6)[0]; so=pe+24+struct.unpack_from('<H',d,pe+20)[0]
def off(rva):
    for i in range(n):
        vs,v,rs,r=struct.unpack_from('<IIII',d,so+40*i+8)
        if v<=rva<v+vs: return rva-v+r
for rva in (0xebdc0,0xe3440):
    o=off(rva); t=[list(struct.unpack_from('<II',d,o+8*i)) for i in range(6)]; print(hex(rva),t)
    k=[x[0] for x in t]; assert sorted(k)==list(range(6)) and k.count(5)==1,k
    v0=t[k.index(0)][1]; i=k.index(5); struct.pack_into('<I',d,o+8*i+4,v0); print('  scenario 5: internal',t[i][1],'->',v0)
c=pe+88; struct.pack_into('<I',d,c,0); s=0
b=bytes(d)+b'\0'*(len(d)&1)
for (w,) in struct.iter_unpack('<H',b): s+=w; s=(s&0xffff)+(s>>16)
struct.pack_into('<I',d,c,(s+len(d))&0xffffffff); open(sys.argv[2],'wb').write(d); print(hashlib.sha256(d).hexdigest())
