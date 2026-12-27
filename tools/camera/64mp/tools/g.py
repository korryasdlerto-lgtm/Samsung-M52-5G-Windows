# g.py <hi> <lo...> : find accesses base+#0xHI,lsl#12 then [x,#lo]
import sys,re,glob
from f import func
hi=sys.argv[1]; lows=set(sys.argv[2:])
for f in sorted(glob.glob('dis/*.txt')):
    last={}
    for l in open(f):
        if '#'+hi+', lsl #12' in l:
            m=re.search(r'add\s+(x\d+),',l); a=int(l.split(':')[0],16)
            if m: last[m[1]]=a
        elif last:
            m=re.search(r'\t(\S+)\t(.*)\[(x\d+), #(\d+)\]',l)
            if m and m[4] in lows and m[3] in last:
                a=int(l.split(':')[0],16)
                if a-last[m[3]]<120: print(l.strip(),' F',hex(func(a)[0]))
