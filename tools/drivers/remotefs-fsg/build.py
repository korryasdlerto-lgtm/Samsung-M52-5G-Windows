"""Build the unsigned patched qcremotefs7280.sys. Usage: build.py original.sys code.bin out.sys"""
import sys,struct,hashlib
src,code,out=sys.argv[1:4]; d=bytearray(open(src,'rb').read()); c=open(code,'rb').read()
assert hashlib.sha256(d).hexdigest().startswith('29ceec58b80c817f'),'unexpected input file'
assert len(c)==0x2D4,hex(len(c))
pe=struct.unpack_from('<I',d,0x3c)[0]; op=pe+24; n,=struct.unpack_from('<H',d,pe+6); o,=struct.unpack_from('<H',d,pe+20)
S=[struct.unpack_from('<IIII',d,op+o+40*i+8) for i in range(n)]
def off(r): return next(rp+r-va for vs,va,rs,rp in S if va<=r<va+rs)
f=off(0x18A20); assert bytes(d[f:f+28])==c[:28],'prologue differs'
d[f:f+len(c)]=c
x=off(0x2C088); h,=struct.unpack_from('<I',d,x); assert h==0x185000C0,hex(h)
struct.pack_into('<I',d,x,h&~(1<<20))          # no exception handler: its scope belonged to the old code
sa,ss=struct.unpack_from('<II',d,op+112+32)    # drop the old signature
if sa: assert sa+ss==len(d); del d[sa:]; struct.pack_into('<II',d,op+112+32,0,0)
struct.pack_into('<I',d,op+64,0); t=0
b=bytes(d)+b'\0'*(len(d)%2)
for i in range(0,len(b),2): t+=b[i]|b[i+1]<<8; t=(t&0xffff)+(t>>16)
struct.pack_into('<I',d,op+64,((t&0xffff)+(t>>16)&0xffff)+len(d))
open(out,'wb').write(d); print(out,len(d),hashlib.sha256(d).hexdigest())
