#!/usr/bin/env python3
"""scan-filter.py IMG scan3-*.txt: prints the hits that are real private data. Microsoft's own strings are dropped: a private key header without a key body, a keyMaterial tag without a stored key."""
import os,re,sys
f=os.open(sys.argv[1],os.O_RDONLY); bad=0
for n in sys.argv[2:]:
    for l in open(n):
        if l.startswith('part '): continue
        k,o=l.rsplit(' ',1); d=os.pread(f,6000,int(o))
        if k in('private key a','rsa key a'): ok=not re.match(rb'BEGIN \w+ PRIVATE KEY-----\s+[A-Za-z0-9+/=\r\n]{60,}',d)
        elif k in('private key w','rsa key w'): ok=not re.match(r'BEGIN \w+ PRIVATE KEY-----\s+[A-Za-z0-9+/=\r\n]{60,}',d.decode('utf-16-le','replace'))
        elif k.startswith('wifi key'):
            t=d.decode('utf-16-le' if k[-1]=='w' else 'latin1','replace'); m=re.match(r'<keyMaterial>([^<\0]*)',t); ok=m.group(1) in('','%s','%ws')
            if not ok: print('wifi text length',len(m.group(1)))
        else: ok=False
        if not ok: print('PRIVATE',k,o.strip()); bad=1
sys.exit(bad)
