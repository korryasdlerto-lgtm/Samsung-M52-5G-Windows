# Checks section rights of a driver and runs FxDriverEntry in an emulator with those rights enforced. Usage: check_driver.py <file.sys>
import sys, struct
from unicorn import *; from unicorn.arm64_const import *
b = open(sys.argv[1], 'rb').read(); pe = struct.unpack_from('<I', b, 0x3c)[0]; ns = struct.unpack_from('<H', b, pe + 6)[0]; oh = pe + 24
ep, = struct.unpack_from('<I', b, oh + 16); base, = struct.unpack_from('<Q', b, oh + 24); size, = struct.unpack_from('<I', b, oh + 56)
dd = lambda i: struct.unpack_from('<II', b, oh + 112 + 8 * i); st = oh + struct.unpack_from('<H', b, pe + 20)[0]
m = bytearray(size); S = []; bad = 0
for i in range(ns):
    o = st + 40 * i; n = b[o:o + 8].rstrip(b'\0').decode(); vs, va, rs, rp = struct.unpack_from('<IIII', b, o + 8); c, = struct.unpack_from('<I', b, o + 36)
    m[va:va + min(rs, vs)] = b[rp:rp + min(rs, vs)]; r, w, x = c >> 30 & 1, c >> 31 & 1, c >> 29 & 1; S.append((n, va, vs, r, w, x))
    p = [] if r else ['not readable']
    if c & 0x20 and not x: p.append('code without execute')
    if w and x: p.append('writable and executable')
    bad += len(p); print('%-8s %05x %5x %s%s%s %s' % (n, va, vs, 'r-'[not r], 'w-'[not w], 'x-'[not x], ', '.join(p)))
imp = {}; FAKE = 0x200000000; o = dd(1)[0]
while struct.unpack_from('<I', m, o + 12)[0]:
    ilt, _, _, dn, iat = struct.unpack_from('<IIIII', m, o); k = 0; s = lambda a: m[a:m.index(0, a)].decode()
    while (v := struct.unpack_from('<Q', m, (ilt or iat) + 8 * k)[0]):
        a = FAKE + 16 * len(imp); imp[a] = s(dn) + '!' + s((v & 0x7fffffff) + 2); struct.pack_into('<Q', m, iat + 8 * k, a); k += 1
    o += 20
ck = struct.unpack_from('<Q', m, dd(10)[0] + 0x58)[0] - base; struct.pack_into('<Q', m, ck, 0x1234567890AB)      # the kernel loader sets the security cookie
u = Uc(UC_ARCH_ARM64, UC_MODE_ARM); u.mem_map(base, (size + 4095) & ~4095, UC_PROT_READ); u.mem_write(base, bytes(m))
for n, va, vs, r, w, x in S: u.mem_protect(base + va, (vs + 4095) & ~4095, r * UC_PROT_READ | w * UC_PROT_WRITE | x * UC_PROT_EXEC)
u.mem_map(FAKE, 0x10000); u.mem_write(FAKE, b'\xc0\x03\x5f\xd6' * 0x4000); u.mem_map(0x300000000, 0x100000); D = 0x300000000; TAB = D + 0x10000; FN = FAKE + 0x8000
for i in range(1000): u.mem_write(TAB + 8 * i, struct.pack('<Q', FN + 16 * i))
END = FAKE + 0xff00; log = []
def hook(u, a, n, _):
    if a in imp:
        log.append(imp[a])
        if imp[a].endswith('WdfVersionBind'):    # (DriverObject, RegistryPath, BindInfo, Globals): the loader fills *BindInfo->FuncTable and *Globals
            bi = u.reg_read(UC_ARM64_REG_X2); q = struct.unpack('<Q', u.mem_read(bi + 32, 8))[0]; cnt = struct.unpack('<I', u.mem_read(bi + 28, 4))[0]
            print('KMDF %d.%d, %d functions' % (*struct.unpack('<II', u.mem_read(bi + 16, 8)), cnt)); u.mem_write(q, struct.pack('<Q', TAB)); u.mem_write(u.reg_read(UC_ARM64_REG_X3), struct.pack('<Q', D + 0x9000))
        u.reg_write(UC_ARM64_REG_X0, 0)
    elif FN <= a < END: log.append('Wdf function %d' % ((a - FN) // 16)); u.reg_write(UC_ARM64_REG_X0, 0)
u.hook_add(UC_HOOK_CODE, hook, begin=FAKE, end=FAKE + 0xffff)
u.reg_write(UC_ARM64_REG_CPACR_EL1, 3 << 20); u.mem_write(D + 0x100, struct.pack('<HHIQ', 2, 4, 0, D + 0x200))
for r, v in ((UC_ARM64_REG_SP, D + 0xf0000), (UC_ARM64_REG_X0, D + 0x1000), (UC_ARM64_REG_X1, D + 0x100), (UC_ARM64_REG_LR, END), (UC_ARM64_REG_X18, D + 0x80000)): u.reg_write(r, v)
try: u.emu_start(base + ep, END, count=200000); print('returned 0x%08x' % (u.reg_read(UC_ARM64_REG_X0) & 0xffffffff)); ok = u.reg_read(UC_ARM64_REG_PC) == END and u.reg_read(UC_ARM64_REG_X0) & 0xffffffff == 0
except UcError as e: print('FAULT', e, 'pc rva %x' % (u.reg_read(UC_ARM64_REG_PC) - base)); ok = False
print('calls:', ', '.join(log)); ok = ok and not bad; print('OK' if ok else 'BAD'); sys.exit(not ok)
