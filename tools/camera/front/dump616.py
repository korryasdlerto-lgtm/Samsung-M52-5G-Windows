import sys,struct; sys.path.insert(0,sys.argv[1]); from v3lib import V3
for f in sys.argv[2:]:
    v=V3(f); a=v.us(v.byid[1]['off'],141); print('###',f.split('/')[-1],'syms',len(v.syms))
    print(' slave %#x idreg %#x id %#x i2cmode %d'%(a[7],a[10],a[11],a[14]), 'a5-14',[hex(x) for x in a[5:15]])
    for n,c,i in (('up',a[15],a[16]),('down',a[17],a[18])):
        p=v.us(v.byid[i]['off'],3*c); print(' power',n,[tuple(p[3*k:3*k+3]) for k in range(c)])
    print(' exp/gain regs',[hex(x) for x in a[19:29]],'scal',a[52:66])
    print(' gh/stream',a[85:93]); print(' pix',a[115:118],v.us(v.byid[a[115]]['off'],4),'124-127',a[124:128])
    i=v.us(v.byid[a[102]]['off'],3); print(' initinfo n=',a[101],i,v.byid[a[102]]['size'])
    r=v.us(v.byid[a[52]]['off'],4); s=v.byid[r[3]]; print(' res',r,'size/each',s['size']/r[2])
    for k in range(r[2]):
        e=v.us(s['off']+192*k,48); nsc=e[1]; sc=v.us(v.byid[e[2]]['off'],8*nsc)
        fps=struct.unpack('<d',struct.pack('<2I',e[10],e[11]))[0]
        print('  m%d llpck %d fll %d opclk %d fps %.2f lanes %d settle %s regs %d'%(k,e[3],e[4],e[7],fps,e[12],(e[8],e[9],e[15]),e[19]))
        for q in range(nsc): print('     stream vc%d dt%#x x%d y%d %dx%d bits %d type %d'%tuple(sc[8*q:8*q+8]))
        print('     e',e)
