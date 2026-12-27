# linear interpretation of the static initialisers of qccamavs7280.sys -> memory image of the formats
import re,struct
import sys
F=sys.argv[1]   # usage: avs-formats.py <factory qccamavs7280.sys> <its disassembly>
d=open(F,'rb').read(); B=0x140000000
sec=[(0x1000,0x2ac00,0x400),(0x2c000,0x5c00,0x2b000),(0x32000,0x15600,0x30c00),(0x73000,0x200,0x47600),(0x74000,0x29200,0x47800)]
def foff(a):
    r=a-B
    for va,n,o in sec:
        if va<=r<va+n: return o+r-va
mem={}
def rb(a,n):
    out=bytearray()
    for i in range(n):
        if a+i in mem: out.append(mem[a+i])
        else:
            o=foff(a+i); out.append(d[o] if o is not None else 0)
    return bytes(out)
def wb(a,b):
    for i,x in enumerate(b): mem[a+i]=x
I={}
for l in open(sys.argv[2],errors='replace'):
    m=re.match(r'\s*([0-9a-f]+):\s+(.*)',l)
    if m: I[int(m[1],16)]=re.sub(r'\s*//.*','',m[2]).split('\t')
def run(start):
    r={'sp':0x7000000,'xzr':0,'wzr':0}; pc=start; un=set()
    num=lambda s:int(s.strip().lstrip('#'),0)
    def g(n):
        n=n.strip()
        if n in('xzr','wzr'): return 0
        if n=='sp': return r['sp']
        v=r.get('x'+n[1:],0); return v&0xffffffff if n[0]=='w' else v
    def s(n,v):
        n=n.strip()
        if n=='sp': r['sp']=v
        elif n not in('xzr','wzr'): r['x'+n[1:]]=v&(0xffffffff if n[0]=='w' else (1<<64)-1)
    vec={}
    for _ in range(60000):
        if pc not in I: un.add('noinsn');break
        op,arg=(I[pc]+[''])[:2]; nx=pc+4
        a=[x.strip() for x in re.findall(r'\[[^\]]*\]!?|[^,\[\]]+',arg) if x.strip()]
        if op=='ret': break
        sz=lambda n:{'w':4,'x':8,'q':16,'d':8,'s':4}[n[0]] if n not in('sp',) else 8
        def addr(i):
            t=a[i]; p=[x.strip() for x in t.strip('[]!').split(',')]; base=g(p[0]); off=0
            if len(p)>1:
                off=num(p[1]) if p[1].startswith('#') else g(p[1])<<(num(p[2].split('#')[1]) if len(p)>2 and '#' in p[2] else 0)
            if t.endswith('!'): s(p[0],base+off); return base+off
            if len(a)>i+1: s(p[0],base+num(a[i+1])); return base
            return base+off
        def getv(n): return vec.get(n[1:],b'\0'*16)[:sz(n)] if n[0] in 'qds' else g(n).to_bytes(sz(n),'little')
        def setv(n,b):
            if n[0] in 'qds': vec[n[1:]]=b.ljust(16,b'\0')
            else: s(n,int.from_bytes(b,'little'))
        try:
            if op=='mov': s(a[0],num(a[1]) if a[1].startswith('#') else g(a[1]))
            elif op=='movk':
                sh=num(a[2].split('#')[1]) if len(a)>2 else 0; s(a[0],g(a[0])&~(0xffff<<sh)|num(a[1])<<sh)
            elif op in('adrp','adr'): s(a[0],num(a[1]))
            elif op in('add','sub','orr'):
                v=num(a[2]) if a[2].startswith('#') else g(a[2])
                if len(a)>3 and 'lsl' in a[3]: v<<=num(a[3].split('#')[1])
                s(a[0],g(a[1])+v if op=='add' else g(a[1])-v if op=='sub' else g(a[1])|v)
            elif op in('str','stur'): wb(addr(1),getv(a[0]))
            elif op=='strh': wb(addr(1),(g(a[0])&0xffff).to_bytes(2,'little'))
            elif op=='strb': wb(addr(1),(g(a[0])&0xff).to_bytes(1,'little'))
            elif op=='stp': t=addr(2); wb(t,getv(a[0])+getv(a[1]))
            elif op in('ldr','ldur'):
                t=addr(1) if a[1].startswith('[') else num(a[1]); setv(a[0],rb(t,sz(a[0])))
            elif op in('ldrh','ldrb'): setv(a[0],rb(addr(1),2 if op=='ldrh' else 1).ljust(4,b'\0'))
            elif op=='ldp': t=addr(2); z=sz(a[0]); x=rb(t,2*z); setv(a[0],x[:z]); setv(a[1],x[z:])
            elif op=='b': nx=num(a[0])
            elif op=='bl':
                if num(a[0])==0x140001160: wb(g('x0'),rb(g('x1'),g('x2')))
                else: un.add('call '+a[0])
            elif op in('tbnz',): pass
            elif op=='tbz': pass
            elif op.startswith('b.') or op in('cbz','cbnz'): un.add('cond')
            elif op in('nop','pacibsp','autibsp'): pass
            else: un.add(op)
        except Exception as e: un.add(op+':'+arg)
        pc=nx
    return un
bad={}
import bisect
A=sorted(I); starts=[a for a in A if I[a][0]=='pacibsp']
gs=set()
for a in A:
    if I[a][0]=='mov' and len(I[a])>1 and re.search(r', #0x(cc0|780|fa0|19fc|500|a20|1440)$',I[a][1]) and a<B+0x1a000:
        gs.add(starts[bisect.bisect_right(starts,a)-1])
print('builders',[hex(x) for x in sorted(gs)])
for p in sorted(gs): print(hex(p),run(p))
for o in range(0x47600,0x47600+0xd8,8):
    p=struct.unpack_from('<Q',d,o)[0]
    if B+0x1000<=p<B+0x2c000:
        for u in run(p): bad.setdefault(u,[]).append(hex(p))
print('init funcs unhandled:',{k:v[:3] for k,v in bad.items()},'bytes',len(mem))

def fmt(p):
    b=rb(p,320); z,w,h=struct.unpack_from('<Iii',b,280); t=struct.unpack_from('<Q',b,248)[0]
    return f"{w}x{h}{b[296:300].decode('latin1')}@{1e7/t if t else 0:.0f}"
def show(k,t,n):
    D={}
    for i in range(n):
        x=fmt(struct.unpack('<Q',rb(B+t+8*i,8))[0]); a,f=x.split('@'); D.setdefault(a,[]).append(f)
    print(k,n,'|',' '.join(a+'@'+','.join(f) for a,f in D.items()))
for k,t,n in (('FRONT 75eb0 other',0x34c40,40),('FRONT 75eb0 m3',0x34650,28),('FRONT 75eb0 m2',0x350c0,29),('FRONT 75fe0 other',0x349b0,59),('FRONT 75fe0 m3',0x34e30,59),('FRONT 75fe0 m2',0x347e0,58),('FRONT 76120 other',0x34290,11),('FRONT 76120 m3',0x345f0,11),('FRONT 76120 m2',0x342f0,11),
 ('REAR 759d0 other',0x33570,77),('REAR 75b10 other',0x32f20,79),('REAR 759d0 m3',0x329b0,71),('REAR 759d0 m2',0x337e0,78)): show(k,t,n)
