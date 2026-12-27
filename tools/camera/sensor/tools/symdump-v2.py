import sys,struct
b=open(sys.argv[1],'rb').read()
print('size',hex(len(b)),'hdr',[hex(x) for x in struct.unpack_from('<12Q',b,0x98)])
o=int(sys.argv[2],16) if len(sys.argv)>2 else 0xe8
n=int(sys.argv[3]) if len(sys.argv)>3 else 60
for k in range(n):
    e=o+k*0x48
    i=struct.unpack_from('<Q',b,e)[0]; name=b[e+8:e+0x28].split(b'\0')[0].decode('latin1')
    f=struct.unpack_from('<4q',b,e+0x28)
    print(hex(e),i,name.ljust(28),[hex(x) for x in f])
