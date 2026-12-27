import sys,struct,re,collections,uuid
b=open(sys.argv[1],'rb').read()
bs=struct.unpack_from('<I',b,0)[0]; print('bufsize',bs,'n',len(b)//bs)
ev=[];types=collections.Counter()
for o in range(0,len(b),bs):
    size,saved,cur=struct.unpack_from('<III',b,o)
    end=min(saved if 0<saved<=bs else bs, bs); p=o+0x48
    while p+8<=o+end:
        sz,mk=struct.unpack_from('<HH',b,p); 
        w,=struct.unpack_from('<I',b,p)
        if w in(0,0xffffffff): break
        hi=b[p+3]; ht=b[p+2]
        if hi&0xf0==0x90:   # WPP message header
            fl,=struct.unpack_from('<H',b,p+6); num,=struct.unpack_from('<H',b,p+4); q=p+8; seq=g=ts=th=None
            if fl&1: seq,=struct.unpack_from('<I',b,q); q+=4
            if fl&2: g=b[q:q+16]; q+=16
            elif fl&4: q+=4
            if fl&8: ts,=struct.unpack_from('<Q',b,q); q+=8
            if fl&0x20: th=struct.unpack_from('<II',b,q); q+=8
            ev.append((ts or 0,g and str(uuid.UUID(bytes_le=g))[:8],num,b[q:p+sz],th)); types['wpp']+=1
        else: types['%02x%02x'%(hi,ht)]+=1; 
        if sz<8: break
        p+=(sz+7)&~7
print(types,len(ev)); ev.sort(key=lambda e:e[0])
import pickle; pickle.dump(ev,open(sys.argv[2],'wb'))
if ev: print('span',ev[0][0],ev[-1][0],(ev[-1][0]-ev[0][0])/1e7)
