#!/usr/bin/env python3
r"""M52: put a panel XML into \\_SB.GPU0._ROM.PCFG of the DSDT (binary AML patch; the stock table does not
round-trip through iasl). Fixes the package lengths of Method _ROM, Device GPU0, Scope \_SB and the table header."""
import sys
src, xmlf, dst = sys.argv[1:4]
d = bytearray(open(src, 'rb').read())
xml = open(xmlf, 'rb').read()
if not xml.endswith(b'\0'):
    xml += b'\0'

def pkg_decode(b, o):
    lead = b[o]; n = lead >> 6
    if n == 0:
        return lead & 0x3F, 1
    v = lead & 0x0F
    for i in range(n):
        v |= b[o + 1 + i] << (4 + 8 * i)
    return v, n + 1

def pkg_encode(length_wo_pkg, nbytes=None):
    # length includes the PkgLength bytes themselves; pick the smallest encoding (or the given size)
    for n in ([nbytes] if nbytes else [1, 2, 3, 4]):
        total = length_wo_pkg + n
        if n == 1 and total < 0x40:
            return bytes([total])
        if n > 1 and total < (1 << (4 + 8 * (n - 1))):
            out = [((n - 1) << 6) | (total & 0x0F)]
            for i in range(n - 1):
                out.append((total >> (4 + 8 * i)) & 0xFF)
            return bytes(out)
    raise ValueError('length too big')

def find_obj(op, name, start=0):
    """find opcode bytes `op` followed by a PkgLength and then `name` (4 chars, possibly after a root/prefix)."""
    i = start
    while True:
        i = d.find(op, i)
        if i < 0:
            return None
        p = i + len(op)
        try:
            ln, nb = pkg_decode(d, p)
        except IndexError:
            return None
        nm = d[p + nb:p + nb + 8]
        if nm.startswith(name) or nm.lstrip(b'\\^').startswith(name):
            return (i, len(op), p, ln, nb)
        i += 1

sb = find_obj(b'\x10', b'_SB_')
gpu = find_obj(b'\x5b\x82', b'GPU0')
rom = find_obj(b'\x14', b'_ROM', gpu[0])
for nm, o in (('Scope _SB', sb), ('Device GPU0', gpu), ('Method _ROM', rom)):
    print('%-12s op@%d pkglen=%d (%d bytes) end=%d' % (nm, o[0], o[3], o[4], o[2] + o[3]))
assert sb[2] + sb[3] >= gpu[2] + gpu[3] and gpu[2] + gpu[3] >= rom[2] + rom[3] and rom[0] > gpu[0] > sb[0]

old = b'\x08PCFG\x11\x03\x01\x00'
pc = d.find(old, rom[0], rom[2] + rom[3])
assert pc > 0 and d.find(old, pc + 1, rom[2] + rom[3]) < 0
# Name (PCFG, Buffer (DWordConst size) { xml })
body = b'\x0c' + len(xml).to_bytes(4, 'little') + xml
new = b'\x08PCFG\x11' + pkg_encode(len(body)) + body
delta = len(new) - len(old)
d[pc:pc + len(old)] = new
# fix enclosing PkgLengths, innermost first; an encoding that grows shifts everything after it (and the outer objects)
for o in (rom, gpu, sb):
    op_at, oplen, p, ln, nb = o
    newlen_wo = ln - nb + delta
    enc = pkg_encode(newlen_wo)
    if len(enc) < nb:
        enc = pkg_encode(newlen_wo, nb)
    grow = len(enc) - nb
    d[p:p + nb] = enc
    delta += grow
    print('  fixed', o[0], 'new pkglen bytes', len(enc), 'total delta', delta)
# table header: length and checksum
d[4:8] = len(d).to_bytes(4, 'little')
d[9] = 0
d[9] = (-sum(d)) & 0xFF
assert sum(d) & 0xFF == 0
open(dst, 'wb').write(d)
print('PCFG', len(xml), 'bytes; DSDT', len(d), 'bytes')
