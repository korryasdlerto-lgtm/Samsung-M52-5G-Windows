import ctypes,struct,sys,glob,re
sys.path.insert(0,'.')
L=ctypes.CDLL('/usr/lib/x86_64-linux-gnu/libLLVM.so.22.1')
for f in ('TargetInfo','Target','TargetMC','Disassembler'): getattr(L,'LLVMInitializeHexagon'+f)()
L.LLVMCreateDisasmCPUFeatures.restype=ctypes.c_void_p
L.LLVMCreateDisasmCPUFeatures.argtypes=[ctypes.c_char_p]*3+[ctypes.c_void_p,ctypes.c_int,ctypes.c_void_p,ctypes.c_void_p]
L.LLVMDisasmInstruction.restype=ctypes.c_size_t
L.LLVMDisasmInstruction.argtypes=[ctypes.c_void_p,ctypes.c_char_p,ctypes.c_uint64,ctypes.c_uint64,ctypes.c_char_p,ctypes.c_size_t]
D=L.LLVMCreateDisasmCPUFeatures(b'hexagon',b'hexagonv68',b'',None,0,None,None)
h=open('mb/modem.b00','rb').read()
phoff=struct.unpack_from('<I',h,28)[0]; n=struct.unpack_from('<H',h,44)[0]
S=[]
for i in range(n):
    t,o,va,pa,fs,ms,fl,al=struct.unpack_from('<8I',h,phoff+32*i)
    try: d=open('mb/modem.b%02d'%i,'rb').read()
    except OSError: d=b''
    S.append((i,va,pa,fs,ms,fl,d))
def dis(va,n):
    """n packets from va"""
    s=next(s for s in S if s[1]<=va<s[1]+len(s[6]) and s[0]>1); d=s[6]; o=va-s[1]
    buf=ctypes.create_string_buffer(4000); out=[]
    while n>0 and o<len(d):
        r=L.LLVMDisasmInstruction(D,d[o:o+64],min(64,len(d)-o),s[1]+o,buf,4000)
        if not r: out.append((s[1]+o,'?? '+d[o:o+4].hex())); o+=4; n-=1; continue
        out.append((s[1]+o,buf.value.decode(errors='replace').replace('\n',' ; ').replace('\t',' '))); o+=r; n-=1
    return out
def find(b):
    r=[]
    for s in S:
        if s[0]<2: continue
        p=s[6].find(b)
        while p>=0: r.append(s[1]+p); p=s[6].find(b,p+1)
    return r
def xref(va):
    """immext-based refs: immext carries va>>6"""
    u=va>>6; w=((u>>14)&0xfff)<<16|(u&0x3fff); r=[]
    import re as _r
    for s in S:
        if s[0]<2 or not s[5]&1: continue
        d=s[6]
        for pp in range(4):
            b=struct.pack('<I',w|pp<<14); p=d.find(b)
            while p>=0:
                if p%4==0: r.append(s[1]+p)
                p=d.find(b,p+1)
    return sorted(r)
def ptr(va): return find(struct.pack('<I',va))
