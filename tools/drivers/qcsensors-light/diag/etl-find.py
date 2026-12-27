import pickle,sys,re,collections
ev=pickle.load(open(sys.argv[1],'rb')); t0=ev[0][0]
def s(d):
    a=[m.group().decode() for m in re.finditer(rb'[\x20-\x7e]{4,}',d)]; w=[m.group().decode('utf-16le') for m in re.finditer(rb'(?:[\x20-\x7e]\0){4,}',d)]; return a+w
n=0
for i,(t,g,k,d,th) in enumerate(ev):
    x=s(d)
    if re.search(sys.argv[2],' '.join(x),re.I):
        print(i,t-t0,g,k,x[:6],d[:24].hex() if len(x)<2 else ''); n+=1
        if n>int(sys.argv[3]): break
