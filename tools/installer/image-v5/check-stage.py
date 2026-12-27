#!/usr/bin/env python3
"""check-stage.py: every stage/drv file vs the installed copy from the phone (phone-now), every file listed in its catalog, catalog signature, files named in the INF present."""
import os,re,struct,hashlib,subprocess,sys
os.chdir(os.path.dirname(os.path.abspath(__file__))); T='/run/media/user/m12work/m52-etw/tools/root/usr/bin/osslsigncode'
def pe(b):
    o=struct.unpack_from('<I',b,60)[0]+24; d=o+(112 if struct.unpack_from('<H',b,o)[0]==0x20b else 96)+32; at,_=struct.unpack_from('<II',b,d); e=at or len(b)
    return b[:o+64]+b[o+68:d]+b[d+8:e]
src={d.split('.inf_')[0]:'phone-now/ds/'+d for d in os.listdir('phone-now/ds')}; bad=0
for n in sorted(os.listdir('stage/drv')):
    p='stage/drv/'+n; c=open(f'{p}/{n}.cat','rb').read(); ch=[]
    ph={f.lower():f for f in os.listdir(src[n])}
    for f in sorted(os.listdir(p)):
        b=open(f'{p}/{f}','rb').read()
        if f.lower().endswith('.cat'): continue
        if b!=open(f'{src[n]}/{ph[f.lower()]}','rb').read(): ch.append(f)
        h=[hashlib.sha256(b).digest(),hashlib.sha1(b).digest()]
        if b[:2]==b'MZ': h+=[hashlib.sha256(pe(b)).digest(),hashlib.sha1(pe(b)).digest()]
        if not any(x in c for x in h): print('NOT IN CAT',n,f); bad+=1
    raw=open(f'{p}/{n}.inf','rb').read(); t=raw.decode('utf-16' if raw[:2]==b'\xff\xfe' else 'latin-1')
    m=re.search(r'\[SourceDisksFiles\](.*?)\n\[',t,re.S|re.I); need=[x.split('=')[0].strip() for x in (m.group(1).splitlines() if m else []) if '=' in x and not x.strip().startswith(';')]
    have={f.lower() for f in os.listdir(p)}; miss=[x for x in need if x.lower() not in have]
    if miss: print('MISSING',n,miss); bad+=1
    v=subprocess.run([T,'verify','-CAfile',os.path.expanduser('~/m52-test-signing/cert3.pem'),'-in',f'{p}/{n}.cat'],capture_output=True,text=True).stdout
    own=b'm52 Test Signing 3' in c
    print(f'{n:24} {"own cert3" if own else "Qualcomm/MS"} files={len(have)} changed vs phone: {ch} sig={"ok" if "Succeeded" in v or not own else "BAD"}')
    if own and 'Succeeded' not in v: bad+=1; print(v[-500:])
print('bad',bad)
