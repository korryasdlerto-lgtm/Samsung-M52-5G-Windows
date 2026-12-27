#!/usr/bin/env python3
"""zero-esp-free.py IMG: zero all free clusters and deleted directory entries' data of a FAT32 image (remains of deleted files)."""
import sys,struct
f=open(sys.argv[1],'r+b'); b=f.read(512); bps,spc,rsv,nf=struct.unpack_from('<HBHB',b,11); assert b[82:87]==b'FAT32'
fs=struct.unpack_from('<I',b,36)[0]; tot=struct.unpack_from('<I',b,32)[0]; f.seek(rsv*bps); fat=f.read(fs*bps)
data=(rsv+nf*fs)*bps; cs=bps*spc; n=(tot*bps-data)//cs; z=bytes(cs); c=0
for i in range(2,n+2):
    if struct.unpack_from('<I',fat,i*4)[0]&0xfffffff==0:
        f.seek(data+(i-2)*cs)
        if f.read(cs)!=z: f.seek(data+(i-2)*cs); f.write(z); c+=1
print('cluster',cs,'zeroed',c,'of',n)
