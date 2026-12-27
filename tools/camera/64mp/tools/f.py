# f.py func <addr> | str <text> | callers <addr>
import sys,pickle,re,bisect,glob
fn,refs,calls=pickle.load(open('x.pkl','rb')); b=open('mft.dll','rb').read()
def off(v):
    for s,o,n in((0x180001000,0x400,0xb23600),(0x180b25000,0xb23a00,0x491600),(0x180fb7000,0xfb5000,0x73a00)):
        if s<=v<s+n: return o+v-s
def va(o):
    for s,f,n in((0x180001000,0x400,0xb23600),(0x180b25000,0xb23a00,0x491600),(0x180fb7000,0xfb5000,0x73a00)):
        if f<=o<f+n: return s+o-f
def st(v):
    o=off(v)
    if o is None: return None
    e=b.find(b'\0',o,o+300); s=b[o:e]
    if len(s)>3 and all(9<=c<127 for c in s): return s.decode()
def func(a): i=bisect.bisect_right(fn,a)-1; return fn[i],(fn[i+1] if i+1<len(fn) else fn[i]+400)
if __name__=='__main__':
    c=sys.argv[1]
    if c=='str':
        t=sys.argv[2].encode(); p=-1
        while (p:=b.find(t,p+1))>=0:
            q=b.rfind(b'\0',0,p)+1; v=va(q)
            print(hex(v),repr(st(v))[:140],[(hex(r),hex(func(r)[0])) for r in refs.get(v,[])])
    elif c=='callers':
        for r in calls.get(int(sys.argv[2],16),[]): print(hex(r),hex(func(r)[0]))
    else:
        s,e=func(int(sys.argv[2],16))
        if len(sys.argv)>3: e=int(sys.argv[3],16)
        rr={}
        for v,l in refs.items():
            for r in l:
                if s<=r<e: rr[r]=v
        print('FUNC',hex(s),hex(e))
        n=(0x180b24600-0x180001000)//8//4096*4096+4096
        for i in range((s-0x180001000)//n,(e-1-0x180001000)//n+1):
            for l in open(f'dis/{i}.txt'):
                a=int(l.split(':')[0],16)
                if s<=a<e:
                    x=''
                    if a in rr: x=' ; '+hex(rr[a])+' '+repr(st(rr[a]))[:110]
                    print(l.rstrip()[-70:]+x)
