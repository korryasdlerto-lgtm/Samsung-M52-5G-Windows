# xref index: adrp+add/ldr -> address ; bl targets ; pdata functions
import struct,re,pickle,glob,bisect
b=open('mft.dll','rb').read()
secs=[(0x180001000,0x400,0xb23600),(0x180b25000,0xb23a00,0x491600),(0x180fb7000,0xfb5000,0x73a00),(0x18133f000,0x1028a00,0x27200)]
fn=set(); o=0x1028a00
for k in range(0x27028//8):
    a=struct.unpack_from('<I',b,o+8*k)[0]
    if a: fn.add(0x180000000+a)
fn=sorted(fn)
refs={}; calls={}
pa=re.compile(r'^ *([0-9a-f]+):\s+(\S+)\s*(.*)$')
for f in sorted(glob.glob('dis/*.txt')):
    reg={}
    for l in open(f):
        m=pa.match(l)
        if not m: continue
        a,op,ar=int(m[1],16),m[2],m[3]
        if op=='adrp':
            r,t=ar.split(',')[:2]; reg[r.strip()]=(int(t.split()[0],16),a)
        elif op in('add','ldr','str','ldrb','strb','ldrsw','ldrh') and '#0x' in ar or op=='ldr':
            mm=re.search(r'(x\d+)(?:, |\s*,\s*)#(0x[0-9a-f]+)',ar)
            if mm and mm[1] in reg and a-reg[mm[1]][1]<200:
                refs.setdefault(reg[mm[1]][0]+int(mm[2],16),[]).append(a)
        elif op=='bl':
            calls.setdefault(int(ar.split()[0],16),[]).append(a)
pickle.dump((fn,refs,calls),open('x.pkl','wb'))
print(len(fn),len(refs),len(calls))
