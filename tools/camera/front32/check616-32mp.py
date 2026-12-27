"""Re-reads the built V2 module and compares every register table with the Samsung V3 source. usage: check616.py <tools dir> <V2> <V3>"""
import sys; sys.path.insert(0,sys.argv[1]); from v2lib import V2; from v3lib import V3
w=V2(sys.argv[2]); v=V3(sys.argv[3]); o=w.byid[1]['off']; a=v.us(v.byid[1]['off'],141)
def r2(c,i):
    s=w.byid[i]; assert s['size']==80*c; out=[]
    for k in range(c):
        e=w.qs(s['off']+80*k,10); out.append((e[2],w.qs(w.byid[e[4]]['off'],e[3]),e[5],e[6],e[7],w.q(w.byid[e[9]]['off'])))
    return out
def r3(c,i):
    s=v.byid[i]; out=[]
    for k in range(c):
        e=v.us(s['off']+40*k,10); out.append((e[2],v.us(v.byid[e[4]]['off'],e[3]),e[5],e[6],e[7],v.u(v.byid[e[9]]['off']) if e[8] else 0))
    return out
i3=v.us(v.byid[a[102]]['off'],3); s=w.byid[w.q(o+82*8)]['off']
assert r2(w.q(s+8),w.q(s+16))==r3(i3[1],i3[2]); print('init OK',i3[1])
for k,(c,i) in enumerate(((85,86),(87,88),(89,90),(91,92))):
    x=r2(1,w.q(o+8*(68+2*k))); assert x==r3(1,a[i]); print('single',hex(x[0][0]),x[0][1])
R=w.qs(w.byid[w.q(o+41*8)]['off'],4); t=w.byid[R[3]]['off']; R3=v.us(v.byid[a[52]]['off'],4); t3=v.byid[R3[3]]['off']
for k,m in enumerate((2,9,0)):
    n=w.qs(t+304*k,38); e=v.us(t3+192*m,48); assert r2(n[18],n[19])==r3(e[19],e[20]); print('mode',m,'regs OK',n[18],w.qs(w.byid[n[2]]['off'],8))
ids=[x['id'] for x in w.syms]; assert len(ids)==len(set(ids)); assert all(0<=x['off'] and x['off']+x['size']<=w.blobsize for x in w.syms if x['size']>0); print('symbols OK',len(ids),'name',bytes(w.b[w.blob+w.byid[4]['off']:][:8]), 'id',hex(w.q(o+72)))
