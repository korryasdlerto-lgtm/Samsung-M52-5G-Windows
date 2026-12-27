#!/usr/bin/env python3
"""compare-final.py: finished image v5 vs (1) image v1-v4 = only intended changes, (2) working phone = what really will be installed."""
import re,os,hashlib,collections
def rd(fs,pre=''):
    d={}
    for f in fs:
        for l in open(f,encoding='utf-8',errors='replace'):
            l=''.join(chr(48+ord(c)-0x2460) if 0x2460<=ord(c)<=0x2469 else c for c in l.strip('\r\n\ufeff')); m=re.match(r'([0-9a-f]{64}|ERR) +\*?(.*)',l)
            if m:
                q=m[2].replace('\\','/').lower(); i=q.find(pre) if pre else -1
                if i>=0: q=q[i+len(pre):]
                d[q.lstrip('./')]=m[1]
    return d
B='../rebuild-v1v4-20261212/check-v1v4/'; I='inventory/'
i5=rd(['img5-ds.sha256']); i4=rd([B+'img-ds.sha256'],'filerepository/'); d5=rd(['img5-drivers.sha256']); d4=rd([B+'img-drivers.sha256'],'drivers/')
print('== образ v5 против v1-v4'); 
for n,a,b in (('хранилище',i5,i4),('drivers',d5,d4)):
    b5={k:v for k,v in a.items()}; print(n,len(a),len(b),'изменены:',[k for k in a if k in b and a[k]!=b[k]],'пропали:',[k for k in b if k not in a][:5],'лишние:',len([k for k in a if k not in b]),[k for k in a if k not in b][:4])
ph=rd([I+f'ds{k}.txt' for k in range(3)],'filerepository/'); pd=rd([I+'drivers.txt'],'system32/drivers/'); tcm=rd(['img5-tcm.sha256'])
# packages v5 installs after the first start
inst={}
for k,v in tcm.items():
    m=re.match(r'(?:v5/drv/([^/]+)|(gpu)|(m52audio))/(.+)$',k)
    if m: inst[((m[1] or ('qcdx7280' if m[2] else 'm52audio')),m[4])]=v
for f in ('m52tcm.sys','m52tcm.inf','m52tcm.cat'): inst[('m52tcm',f)]=tcm[f]
used={l.strip() for l in open('pull-list.txt')}; junk=re.compile(r'\.(pnf|orig|gw3le|nolossy|v\d+|pre.*|was-.*|preclick)$'); same=0; g=collections.defaultdict(list)
print('\n== телефон против образа v5: пакеты драйверов')
for p,h in sorted(ph.items()):
    pk,f=p.split('/',1); n=pk.split('.inf_')[0]
    if junk.search(f): continue
    if p in i5 and i5[p]==h: same+=1; continue
    if p in i5: g['ОТЛИЧАЕТСЯ '+pk].append(f'{f} образ {i5[p][:8]} телефон {h[:8]}'); continue
    if (n,f) in inst and pk in {u.lower() for u in used}:
        if inst[(n,f)]==h: same+=1
        else: g['ОТЛИЧАЕТСЯ '+n].append(f'{f} образ {inst[(n,f)][:8]} телефон {h[:8]}')
        continue
    g[('старая версия, не берём ' if n in {x[0] for x in inst} else 'НЕТ В ОБРАЗЕ ')+pk].append(f)
print('совпало файлов:',same)
for k,v in sorted(g.items()): print('  ',k,v if len(v)<4 else f'{len(v)} файлов')
print('\n== drivers: наши'); ours=re.compile(r'^(qc|m52|sm57|a52|syna)')
app={k.split('/')[-1]:v for k,v in tcm.items() if k.startswith(('v5/app/','v5/drv/m52s2'))}
for p,h in sorted(pd.items()):
    if ours.match(p) and d5.get(p)!=h: print('  ',p,'телефон',h[:8],'образ',(d5.get(p) or app.get(p) or 'нет')[:8])
other=[p for p in pd if not ours.match(p) and p in d5 and d5[p]!=pd[p]]; print('   системных файлов новее из-за обновления Windows:',len(other))
