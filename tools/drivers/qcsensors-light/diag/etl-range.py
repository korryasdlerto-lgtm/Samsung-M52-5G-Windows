import pickle,sys,re
ev=pickle.load(open(sys.argv[1],'rb')); t0=ev[0][0]
for i in range(int(sys.argv[2]),int(sys.argv[3])):
    t,g,k,d,th=ev[i]; txt=''.join(chr(c) if 32<=c<127 else ('|' if c==10 else '.') for c in d)
    print(i,t-t0,g,k,len(d), (d.hex() if len(d)<=24 else '')+'  '+re.sub(r'\s+',' ',txt)[:3500])
