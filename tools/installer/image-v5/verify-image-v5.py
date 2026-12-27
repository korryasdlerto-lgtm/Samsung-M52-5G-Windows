#!/usr/bin/env python3
"""verify-image-v5.py: reads v1v5-win.img back with ntfscat (not mounted) and compares every file of image-v5.list; GPU folder as a whole vs stage; no debug or private files in our folders."""
import subprocess,hashlib,os,sys,re
from concurrent.futures import ThreadPoolExecutor
os.chdir(os.path.dirname(os.path.abspath(__file__))); I='v1v5-win.img'
cat=lambda p:hashlib.sha256(subprocess.run(['ntfscat','-f',I,'/'+p],capture_output=True).stdout).hexdigest()
L=[l.rstrip('\n').split('  ',1) for l in open('image-v5.list')]; g='stage/drv/qcdx7280/'
real={x.lower():x for x in subprocess.run(['ntfsls','-f','-p','/m52tcm/gpu',I],capture_output=True,text=True).stdout.split()}   # .dll/.DLL
L+=[(hashlib.sha256(open(g+f,'rb').read()).hexdigest(),'m52tcm/gpu/'+real.get(f.lower(),f)) for f in os.listdir(g)]
with ThreadPoolExecutor(3) as x: r=list(x.map(lambda a:(a[1],cat(a[1])==a[0]),L))
bad=[p for p,k in r if not k]; print('checked',len(r),'bad',bad)
out=subprocess.run(['ntfsls','-f','-R','-p','/m52tcm',I],capture_output=True,text=True).stdout
print('suspicious:',[l for l in out.splitlines() if re.search(r'\.(orig|PNF|etl|log)$|\.pre|\.was|ROT|qsc|peek|fuse|memchk|camxoverride|-done\.flag|-try',l,re.I)])
sys.exit(bool(bad))
