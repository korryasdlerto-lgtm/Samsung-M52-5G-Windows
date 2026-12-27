"""Make qcremotefs7280.sys = Qualcomm Normal variant + our fsg read fix (from 20261210).
Takes the unsigned fixed ReadOnly build and restores the two instructions the ReadOnly variant disables.
Usage: build_normal.py fixed-readonly-unsigned.sys normal.sys readonly.sys out.sys"""
import sys,struct,hashlib
fx,nm,ro,out=sys.argv[1:5]
F=bytearray(open(fx,'rb').read()); N=open(nm,'rb').read(); R=open(ro,'rb').read()
H=lambda b:hashlib.sha256(b).hexdigest()
assert H(F).startswith('b95952318d7f6ff2'),'unexpected fixed build'
assert H(N).startswith('8245f59801c7e740'),'unexpected Normal'
assert H(R).startswith('29ceec58b80c817f'),'unexpected ReadOnly'
pe=struct.unpack_from('<I',N,0x3c)[0]; op=pe+24; n,=struct.unpack_from('<H',N,pe+6); o,=struct.unpack_from('<H',N,pe+20)
S=[struct.unpack_from('<IIII',N,op+o+40*i+8) for i in range(n)]
off=lambda r:next(rp+r-va for vs,va,rs,rp in S if va<=r<va+rs)
for rva,want_ro,want_n in ((0x3848,'00008052','00013fd6'),(0x1817c,'00008052','9fdeff97')):
    f=off(rva); assert F[f:f+4].hex()==want_ro and R[f:f+4].hex()==want_ro and N[f:f+4].hex()==want_n,hex(rva)
    F[f:f+4]=N[f:f+4]
struct.pack_into('<I',F,op+64,0); t=0
b=bytes(F)+b'\0'*(len(F)%2)
for i in range(0,len(b),2): t+=b[i]|b[i+1]<<8; t=(t&0xffff)+(t>>16)
struct.pack_into('<I',F,op+64,((t&0xffff)+(t>>16)&0xffff)+len(F))
# every byte must now equal Normal, except our fsg function, the xdata flag and the checksum
sa,_=struct.unpack_from('<II',N,op+112+32); Nb=N[:sa]
assert len(F)==len(Nb)
allowed=set(range(off(0x18A20),off(0x18A20)+0x2D4))|set(range(off(0x2C088),off(0x2C088)+4))|set(range(op+64,op+68))|set(range(op+144,op+152))  # checksum, signature directory (no signature yet)
bad=[i for i in range(len(F)) if F[i]!=Nb[i] and i not in allowed]
assert not bad,[hex(i) for i in bad[:10]]
print('differs from Normal only in allowed ranges:',sum(1 for i in range(len(F)) if F[i]!=Nb[i]),'bytes')
open(out,'wb').write(F); print(out,len(F),H(F))
