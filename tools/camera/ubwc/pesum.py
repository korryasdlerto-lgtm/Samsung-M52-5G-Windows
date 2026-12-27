import sys,struct
for f in sys.argv[1:]:
    d=bytearray(open(f,'rb').read()); o=struct.unpack_from('<I',d,0x3c)[0]+0x58; cur=struct.unpack_from('<I',d,o)[0]; struct.pack_into('<I',d,o,0); n=len(d)
    if n&1: d+=b'\0'
    s=sum(struct.unpack(f'<{len(d)//2}H',d))
    while s>>16: s=(s&0xffff)+(s>>16)
    print(f,hex(cur),hex(s+n),'OK' if cur==s+n else 'BAD')
