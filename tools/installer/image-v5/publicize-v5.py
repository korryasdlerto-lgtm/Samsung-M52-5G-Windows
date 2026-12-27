#!/usr/bin/env python3
"""publicize-v5.py: v1v5-win.img / v5-esp.img (PC copies) -> public: no ssh (key, sshd installer), no kernel debugger, no install log; free clusters zeroed (holes), so deleted data is not packed."""
import os,subprocess,time,ctypes,struct
os.chdir(os.path.dirname(os.path.abspath(__file__))); I='v1v5-win.img'; M=os.path.expanduser('~/.cache/m52-v5-mnt')
subprocess.run(['ntfs-3g','-o','rw,norecover',I,M],check=True); n=0
try:
    for d in ('ssh','kd'):
        for p,ds,fs in os.walk(f'{M}/m52tcm/{d}',topdown=False):
            for f in fs:
                q=f'{p}/{f}'; s=os.path.getsize(q)
                with open(q,'r+b') as h: h.write(b'\0'*s); h.flush(); os.fsync(h.fileno())
                os.remove(q); n+=1
            os.rmdir(p)
finally:
    os.sync()
    for i in range(10):
        if subprocess.run(['fusermount3','-u',M]).returncode==0: break
        time.sleep(2)
print('removed files',n)
b=open(I,'rb').read(512); cs=struct.unpack_from('<H',b,11)[0]*b[13]; total=struct.unpack_from('<Q',b,40)[0]*512//cs
bm=subprocess.run(['ntfscat',I,'$Bitmap'],capture_output=True,check=True).stdout
libc=ctypes.CDLL(None,use_errno=True); libc.fallocate64.argtypes=[ctypes.c_int,ctypes.c_int,ctypes.c_int64,ctypes.c_int64]
fd=os.open(I,os.O_RDWR); st=None; freed=0
def punch(a,e):
    global freed
    if libc.fallocate64(fd,3,a*cs,(e-a)*cs): raise OSError(ctypes.get_errno(),'fallocate')
    freed+=e-a
k=0
while k<total:
    if k%8==0 and bm[k//8]==(255 if st is None else 0): k+=8; continue   # whole byte without a change
    u=bm[k//8]>>(k%8)&1
    if not u and st is None: st=k
    if u and st is not None: punch(st,k); st=None
    k+=1
if st is not None: punch(st,total)
os.fsync(fd); os.close(fd); print('free clusters zeroed',freed,'of',total)
z='zero.tmp'; s=int(subprocess.run("mdir -i v5-esp.img ::/m52-install.log | awk '/log/{print $3; exit}'",shell=True,capture_output=True,text=True).stdout or 0)
subprocess.run(['mdel','-i','v5-esp.img','::/m52-install.log'],check=True)
