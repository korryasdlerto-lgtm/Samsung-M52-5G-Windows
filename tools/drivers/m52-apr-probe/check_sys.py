# Checks section rights and imports of a small WDM driver (m52apr.sys, m52amp.sys) and runs its entry in an emulator up to the first kernel call that fails.
# Usage: PYTHONPATH=<unicorn> check_sys.py <file.sys> [kernel function that fails, default IoGetDeviceInterfaces]
import struct, sys
from unicorn import *; from unicorn.arm64_const import *
b = open(sys.argv[1], 'rb').read(); pe, = struct.unpack_from('<I', b, 0x3c); ns, = struct.unpack_from('<H', b, pe + 6); oh = pe + 24
assert struct.unpack_from('<H', b, pe + 4)[0] == 0xAA64 and struct.unpack_from('<H', b, oh + 68)[0] == 1
ep, = struct.unpack_from('<I', b, oh + 16); base, = struct.unpack_from('<Q', b, oh + 24); size, = struct.unpack_from('<I', b, oh + 56); st = oh + struct.unpack_from('<H', b, pe + 20)[0]
dd = lambda i: struct.unpack_from('<II', b, oh + 112 + 8 * i); m = bytearray(size); S = []; bad = 0
for i in range(ns):
    o = st + 40 * i; vs, va, rs, rp = struct.unpack_from('<IIII', b, o + 8); c, = struct.unpack_from('<I', b, o + 36); n = min(vs, rs); m[va:va + n] = b[rp:rp + n]
    r, w, x = c >> 30 & 1, c >> 31, c >> 29 & 1; bad += (w and x) or not r or (c & 0x20 and not x); S.append((va, vs, r, w, x)); print(b[o:o + 8].rstrip(b'\0').decode(), hex(va), hex(vs), 'r' * r + 'w' * w + 'x' * x)
FAIL = (sys.argv + ['IoGetDeviceInterfaces'])[2]; F = 0x200000000; imp = {}; o = dd(1)[0]; s = lambda a: m[a:m.index(0, a)].decode()
while struct.unpack_from('<I', m, o + 12)[0]:
    ilt, _, _, dn, iat = struct.unpack_from('<5I', m, o); k = 0
    while (v := struct.unpack_from('<Q', m, (ilt or iat) + 8 * k)[0]): a = F + 16 * len(imp); imp[a] = s(dn) + '!' + s((v & 0x7fffffff) + 2); struct.pack_into('<Q', m, iat + 8 * k, a); k += 1
    o += 20
print('imports:', ', '.join(sorted(imp.values()))); struct.pack_into('<Q', m, struct.unpack_from('<Q', m, dd(10)[0] + 0x58)[0] - base, 0x1234567890AB)
u = Uc(UC_ARCH_ARM64, UC_MODE_ARM); u.mem_map(base, (size + 4095) & ~4095); u.mem_write(base, bytes(m)); u.mem_protect(base, (size + 4095) & ~4095, UC_PROT_READ)
for va, vs, r, w, x in S: u.mem_protect(base + va, (vs + 4095) & ~4095, r * UC_PROT_READ | w * UC_PROT_WRITE | x * UC_PROT_EXEC)
u.mem_map(F, 0x10000); u.mem_write(F, b'\xc0\x03\x5f\xd6' * 0x4000); K = 0x300000000; u.mem_map(K, 0x100000); END = F + 0xff00; log = []
def hook(u, a, n, _):
    if a in imp: f = imp[a].split('!')[1]; log.append(f); u.reg_write(UC_ARM64_REG_X0, 0xC000000E if f == FAIL else 0)
u.hook_add(UC_HOOK_CODE, hook, begin=F, end=F + 0xffff); u.reg_write(UC_ARM64_REG_CPACR_EL1, 3 << 20)
for r, v in ((UC_ARM64_REG_SP, K + 0xf0000), (UC_ARM64_REG_X0, K + 0x1000), (UC_ARM64_REG_X1, K + 0x100), (UC_ARM64_REG_LR, END), (UC_ARM64_REG_X18, K + 0x80000)): u.reg_write(r, v)
u.emu_start(base + ep, END, count=200000); r = u.reg_read(UC_ARM64_REG_X0) & 0xffffffff; print('calls:', ', '.join(log)); print('returned %08x' % r)
ok = r == 0xC000000E and u.reg_read(UC_ARM64_REG_PC) == END and not bad; print('OK' if ok else 'BAD'); sys.exit(not ok)
