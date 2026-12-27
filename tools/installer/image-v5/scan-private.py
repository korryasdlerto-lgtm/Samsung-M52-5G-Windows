import sys,os
f=os.open(sys.argv[1],os.O_RDONLY); part,n=int(sys.argv[2]),int(sys.argv[3]); key=open(os.path.dirname(os.path.abspath(__file__))+'/k.txt').read().strip(); assert len(key)>50
L=[]
for name,s in (('ssh key body',key[24:50]),('mail','korryasdlerto'),('user profile','\\Users\\'+os.environ['WINUSER']),('home','/home/user'),('wifi key','<keyMaterial>'),('private key','BEGIN OPENSSH PRIVATE'),('rsa key','BEGIN RSA PRIVATE'),('pc name','MININT-8BTVI1D')):
    L+=[(name+' a',s.encode()),(name+' w',s.encode('utf-16-le'))]
B=1<<23; bl=set(); p=0
while 1:
    try: a=os.lseek(f,p,os.SEEK_DATA)
    except OSError: break
    b=os.lseek(f,a,os.SEEK_HOLE); bl.update(range(a//B,(b-1)//B+1)); p=b
bl=sorted(bl); my=bl[len(bl)*part//n:len(bl)*(part+1)//n]
for i in my:
    d=os.pread(f,B+300,i*B); os.posix_fadvise(f,i*B,B,os.POSIX_FADV_DONTNEED)
    for k,s in L:
        j=d.find(s)
        while j>=0: print(k,i*B+j,flush=True); j=d.find(s,j+1)
print('part',part,'MiB',len(my)*8,'of',len(bl)*8)
