import struct,subprocess,sys
f=sys.argv[1]; d=open(f,'rb').read()
pe=struct.unpack_from('<I',d,0x3c)[0]; n=struct.unpack_from('<H',d,pe+6)[0]; opt=struct.unpack_from('<H',d,pe+20)[0]
base=struct.unpack_from('<Q',d,pe+24+24)[0]
out=open(sys.argv[2],'w')
for i in range(n):
    o=pe+24+opt+40*i; nm=d[o:o+8].rstrip(b'\0').decode(); vs,va,rs,rp=struct.unpack_from('<IIII',d,o+8); ch=struct.unpack_from('<I',d,o+36)[0]
    print(nm,hex(base+va),hex(vs),hex(rp),hex(ch))
    if ch&0x20000000:
        subprocess.run(['dd','if='+f,'of=sec.bin','bs=1M','iflag=skip_bytes,count_bytes',f'skip={rp}',f'count={rs}','status=none'])
        out.flush(); subprocess.run(['aarch64-linux-gnu-objdump','-D','-b','binary','-m','aarch64',f'--adjust-vma={hex(base+va)}','sec.bin'],stdout=out)
