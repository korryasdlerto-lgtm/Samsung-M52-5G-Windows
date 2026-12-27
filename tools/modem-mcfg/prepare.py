"""Map every file of the installed A52s MCFG package to the M52 file with the same modem path."""
import re,os,hashlib,struct,subprocess,sys
D,A=sys.argv[1:3]; H=lambda b:hashlib.sha256(b).hexdigest()
t=open(D+'/a52s_mcfg.inf.txt').read(); m={}
for k,n,v in re.findall(r'HKR,\s*Mappings\\TFTP\\Default\\([0-9a-f]{64}),"(Local|Remote)",%REG_SZ%,\s*(\S+)',t): m.setdefault(k,{})[n]=v
def root(v):
    r=[];i=0
    while (i:=v.find(b'\x30\x82',i))>=0:
        n=struct.unpack('>H',v[i+2:i+4])[0]+4; c=v[i:i+n]
        if 300<n<4096 and len(c)==n and subprocess.run(['openssl','x509','-inform','DER','-noout'],input=c,capture_output=True).returncode==0: r.append(H(c)[:8]); i+=n
        else: i+=2
    return r
fw=open(sys.argv[3],'rb').read(); seg=[]; ph=struct.unpack_from('<I',fw,28)[0]
for i in range(struct.unpack_from('<H',fw,44)[0]):
    p=struct.unpack_from('<8I',fw,ph+32*i)
    if (p[6]>>24)&7==2: seg.append(root(fw[p[1]:p[1]+p[4]]))
print('modem firmware cert chains (last = root):',seg)
ci={os.path.relpath(os.path.join(a,f),D+'/mcfg').lower():os.path.join(a,f) for a,_,fs in os.walk(D+'/mcfg') for f in fs}   # FAT names, case-insensitive
out=[]; miss=[]; kinds={'path':0,'old content':0,'other':0}
for k,x in m.items():
    R=x['Remote']; L=x['Local'].split('%13%\\')[1].replace('\\','/'); old=open(A+'/'+L,'rb').read()
    cand={H(s.encode(e)) for s in(R,R.lower(),R.replace('\\','/'),R.replace('\\','/').lower()) for e in('utf-8','utf-16le')}
    
    if k not in cand: print('key is not the path hash:',R)
    kinds['old content' if H(old)==k else 'path' if k in cand else 'other']+=1
    q=R.split('\\image\\')[1].replace('\\','/'); s=ci.get((q.split('modem_pr/')[1] if 'modem_pr/' in q else q.split('/')[-1]).lower(),'')
    if not os.path.isfile(s): miss.append((L,q)); continue
    new=open(s,'rb').read(); n=D+'/new/'+L; os.makedirs(os.path.dirname(n),exist_ok=True); open(n,'wb').write(new); out.append((H(old),H(new),L,q))
    if 'mcfg' in q and q.endswith('.mbn'): print(L,'<-',q,'roots old',root(old)[-1:],'new',root(new)[-1:])
print('mappings',len(m),'key is',kinds,'replace',len(out),'of them identical',sum(a==b for a,b,_,_ in out)); print('not in M52:',[l for l,_ in miss])
open(D+'/manifest.txt','w').write(''.join(f'{a} {b} {l}\n' for a,b,l,_ in out if a!=b))
