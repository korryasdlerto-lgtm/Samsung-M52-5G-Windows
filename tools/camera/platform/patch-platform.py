# qccamplatform7280.sys: the CCI DPC (+0xdb30) must not touch registers of a CCI core that is closed.
# The unused "no context" log block (+0xdbcc) becomes checks of the register pointers; any zero pointer -> normal exit (+0xde0c).
# +0 is the first pointer cleared on close, +128 is the last one set on open that the DPC uses.
import sys,struct,hashlib
src,dst=sys.argv[1:3]; d=bytearray(open(src,'rb').read())
assert hashlib.sha256(d).hexdigest().startswith('8d4e3dc9b53041e6'),'wrong input'
off=lambda rva: rva-0x1000+0x400
OUT=0xde0c
def cbz(rt,pc): return 0xB4000000|(((OUT-pc)>>2&0x7ffff)<<5)|rt
def ldr(rt,rn,imm): return 0xF9400000|((imm//8)<<10)|(rn<<5)|rt
pc=0xdbc8; code=[cbz(22,pc)]
for f in (0,16,24,32,128):
    code.append(ldr(8,22,f)); code.append(cbz(8,pc+4*len(code)))
code.append(0x14000000|((0xdc00-(pc+4*len(code)))>>2))
while pc+4*len(code)<0xdc00: code.append(0xD503201F)
assert len(code)==14 and struct.unpack_from('<I',d,off(pc))[0]==0xb50001d6
struct.pack_into('<14I',d,off(pc),*code)
o=struct.unpack_from('<I',d,0x3c)[0]+0x58; struct.pack_into('<I',d,o,0); b=bytes(d)+(b'\0' if len(d)&1 else b'')
s=sum(struct.unpack(f'<{len(b)//2}H',b))
while s>>16: s=(s&0xffff)+(s>>16)
struct.pack_into('<I',d,o,s+len(d))
open(dst,'xb').write(d)
