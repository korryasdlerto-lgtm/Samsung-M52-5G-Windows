"""Run the patched read path in an emulator with mocked kernel calls. Usage: test_emul.py driver.sys sdf.img"""
import sys,struct
from unicorn import *; from unicorn.arm64_const import *
d=open(sys.argv[1],'rb').read(); sdf=open(sys.argv[2],'rb').read(); fsg=sdf[24576:24576+3145728]
B=0x140000000; STK=0x200000000; HEAP=0x300000000; PHY=0x400000000; IMP=0x500000000; RET=0x600000000; PB=0x9C900000
pe=struct.unpack_from('<I',d,0x3c)[0]; op=pe+24; n,=struct.unpack_from('<H',d,pe+6); o,=struct.unpack_from('<H',d,pe+20)
S=[struct.unpack_from('<IIII',d,op+o+40*i+8) for i in range(n)]
def off(r): return next(rp+r-va for vs,va,rs,rp in S if va<=r<va+rs)
imps={}; p=off(struct.unpack_from('<I',d,op+112+8)[0])
while True:
    ilt,_,_,nm,iat=struct.unpack_from('<IIIII',d,p)
    if not nm: break
    k=0
    while True:
        v,=struct.unpack_from('<Q',d,off(ilt)+8*k)
        if not v: break
        imps[iat+8*k]='ord' if v>>63 else d[off(v)+2:off(v)+90].split(b'\0')[0].decode(); k+=1
    p+=20
X=[globals()['UC_ARM64_REG_X%d'%i] for i in range(31)]
class M:
    def __init__(s,disks,short=False,openerr=None):
        s.disks=disks; s.short=short; s.calls=[]; s.h={}; s.heap=HEAP+0x1000; s.bad=None
        u=s.u=Uc(UC_ARCH_ARM64,UC_MODE_ARM); u.mem_map(B,0x50000)
        for vs,va,rs,rp in S: u.mem_write(B+va,d[rp:rp+min(rs,vs or rs)])
        for a,sz in((STK,0x40000),(HEAP,0x1000000),(PHY,0x280000),(IMP,0x10000),(RET,0x1000)): u.mem_map(a,sz)
        u.mem_write(IMP,b'\xc0\x03\x5f\xd6'*0x4000); s.names={}
        for i,(r,nm) in enumerate(imps.items()): u.mem_write(B+r,struct.pack('<Q',IMP+16*i)); s.names[IMP+16*i]=nm
        ctx=HEAP; u.mem_write(B+0x2F5E0,struct.pack('<Q',ctx)); u.mem_write(B+0x2F55C,struct.pack('<I',4096))
        u.mem_write(PHY,b'\xEE'*0x280000)
        u.hook_add(UC_HOOK_CODE,s.imp,begin=IMP,end=IMP+0xffff)
    def r(s,i): return s.u.reg_read(X[i])
    def q(s,a,f='<Q'): return struct.unpack(f,s.u.mem_read(a,struct.calcsize(f)))[0]
    def imp(s,u,a,sz,_):
        nm=s.names.get(a)
        if nm is None: s.bad='jump to %x'%a; u.emu_stop(); return
        ret=0; sp=u.reg_read(UC_ARM64_REG_SP)
        if nm=='RtlInitUnicodeString':
            t=s.r(1); l=0
            while s.q(t+l,'<H'): l+=2
            u.mem_write(s.r(0),struct.pack('<HHIQ',l,l+2,0,t))
        elif nm=='ZwCreateFile':
            oa=s.r(2); L,root,on,at=s.q(oa,'<I'),s.q(oa+8),s.q(oa+16),s.q(oa+24,'<I'); us=s.q(on,'<H'); name=bytes(u.mem_read(s.q(on+8),us)).decode('utf-16le')
            assert L==48 and root==0 and at==0x240 and s.q(oa+32)==0 and s.q(oa+40)==0
            assert s.r(1)&0xffffffff==0x80100000 and s.r(6)&0xffffffff==3 and s.r(7)&0xffffffff==1 and s.q(sp,'<I')==0x60 and s.q(sp+8)==0 and s.q(sp+16,'<I')==0
            s.calls.append(('open',name))
            if name in s.disks: h=0x100+len(s.calls); s.h[h]=name; u.mem_write(s.r(0),struct.pack('<Q',h))
            else: ret=0xC0000034
        elif nm=='ZwReadFile':
            h=s.r(0); data=s.disks[s.h[h]]; l=s.r(6)&0xffffffff; of=s.q(s.r(7)); assert s.r(1)==s.r(2)==s.r(3)==0 and s.q(sp)==0 and l%4096==0 and of%4096==0
            b=data[of:of+l]; 
            if s.short and of!=8192: b=b[:512]
            s.calls.append(('read',s.h[h],of,l)); u.mem_write(s.r(5),b); u.mem_write(s.r(4),struct.pack('<QQ',0,len(b)))
        elif nm=='ZwClose': del s.h[s.r(0)]
        elif nm in('ExAllocatePool2','ExAllocatePoolWithTag'):
            l=s.r(1); ret=s.heap; s.heap+=(l+0x1fff)&~0xfff
        elif nm in('MmMapIoSpaceEx','MmMapIoSpace'):
            s.calls.append(('map',hex(s.r(0)),s.r(1))); assert PB<=s.r(0) and s.r(0)+s.r(1)<=PB+0x280000; ret=PHY+s.r(0)-PB
        elif nm in('ExFreePoolWithTag','MmUnmapIoSpace','ExFreePool'): s.calls.append((nm,))
        else: s.calls.append(('OTHER',nm)); 
        u.reg_write(X[0],ret)
    def run(s,rva,*a):
        u=s.u; sp=STK+0x30000; u.reg_write(UC_ARM64_REG_SP,sp); u.reg_write(X[30],RET)
        for i in range(19,30): u.reg_write(X[i],0x1111*i)
        for i,v in enumerate(a): u.reg_write(X[i],v)
        u.emu_start(B+rva,RET,count=80_000_000); assert not s.bad,s.bad
        assert u.reg_read(UC_ARM64_REG_PC)==RET and u.reg_read(UC_ARM64_REG_SP)==sp
        for i in range(19,30): 
            if i not in (26,28): assert s.r(i)==0x1111*i,('x%d'%i)
        assert not s.h,'leaked handle'
        return s.r(0)&0xffffffff
N='\\Device\\Harddisk%d\\Partition0'; zero=bytes(1<<20)
real={N%i:zero for i in range(5)}; real[N%5]=sdf
G=HEAP+0x200; LN=HEAP+0x240; BUF=HEAP+0x800000
def direct(m,of,l,buf=BUF):
    m.u.mem_write(G,bytes(m.u.mem_read(B+0x2D500,16))); m.u.mem_write(LN,struct.pack('<I',l)); return m.run(0x18A20,HEAP,G,of,l,LN,buf)
for of,l in((0,4096),(4096,8192),(0,1<<20),(3145728-4096,4096),(0,3145728)):
    m=M(real); s=direct(m,of,l); assert s==0 and bytes(m.u.mem_read(BUF,l))==fsg[of:of+l] and m.q(LN,'<I')==l; print('direct',of,l,'ok')
for of,l,e in((3145728,4096,0xC000000D),(3145728-4096,8192,0xC000000D),(512,4096,0xC000000D),(0,512,0xC000000D),(0,0,0xC000000D)):
    s=direct(M(real),of,l); assert s==e,hex(s); print('reject',of,l,hex(s))
assert direct(M(real),0,4096,0)==0xC000000D
m=M({k:v for k,v in real.items() if k!=N%5}); assert direct(m,0,4096)==0xC0000034; print('no fsg disk -> c0000034, opens',sum(c[0]=='open' for c in m.calls))
assert direct(M(real,short=True),0,4096)==0xC0000185; print('short read -> c0000185')
m=M({N%0:zero,N%7:sdf}); assert direct(m,0,4096)==0 and bytes(m.u.mem_read(BUF,4096))==fsg[:4096]; print('renumbered disk ok')
def filerw(sec,phys,cnt):
    m=M(real); e=HEAP+0x400; m.u.mem_write(e,b'\x01/boot/modem_fsg\0'); s=m.run(0x3608,e,0,sec,phys,cnt); return m,s
for sec,phys,cnt in((1,PB+0x200,1),(0,PB,1),(0,PB,8),(8,PB+0x1000,64),(3,PB+0x600,20),(0,PB,4096)):
    m,s=filerw(sec,phys,cnt); g=bytes(m.u.mem_read(PHY,0x280000)); a=phys-PB; l=cnt*512
    ok=g[a:a+l]==fsg[sec*512:sec*512+l]; clean=g[:a]==b'\xEE'*a and g[a+l:]==b'\xEE'*(0x280000-a-l)
    print('FileRW sector',sec,'count',cnt,'ret',s,'data',ok,'rest untouched',clean,[c for c in m.calls if c[0] in('OTHER','map')]); assert s==0 and ok and clean
print('ALL OK')
