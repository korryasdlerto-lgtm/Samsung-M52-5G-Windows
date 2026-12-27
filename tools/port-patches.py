# M52 Windows port: carry the binary patches of mu_aloha_platforms KodiakPkg/Device/qcom-qrd7325/PatchedBinaries over to the
# M52 builds of the same DXE modules (other BOOT.MXF version, other offsets).
#
# For every patch the instructions around it in the ORIGINAL reference module are turned into a masked pattern (branch, adrp,
# cbz/cbnz, b.cond, add/ldr/str immediates masked, registers kept), the pattern is searched in the M52 module and, when it
# is found exactly once, the same change is made there. Branch targets are recomputed from the M52 instruction itself.
#
# usage: python3 port-patches.py <qrd7325 device dir> <module map from map-modules.py> <xbl dump dir> <output dir>
import os, struct, sys

NOP = 0xD503201F
MOV_W0_0 = 0x52800000
MOV_X0_0 = 0xD2800000
RET = 0xD65F03C0

def mask_of(w):
    if (w & 0x7C000000) == 0x14000000: return 0xFC000000          # b / bl imm26
    if (w & 0x1F000000) == 0x10000000: return 0x9F00001F          # adr / adrp
    if (w & 0x7E000000) == 0x34000000: return 0xFF00001F          # cbz / cbnz
    if (w & 0x7E000000) == 0x36000000: return 0xFFF8001F          # tbz / tbnz
    if (w & 0xFF000010) == 0x54000000: return 0xFF00001F          # b.cond
    if (w & 0x7F800000) == 0x11000000: return 0xFFC003FF          # add/sub imm
    if (w & 0x3B000000) == 0x39000000: return 0xFFC003FF          # ldr/str unsigned imm
    if (w & 0x3B000000) == 0x18000000: return 0xFF00001F          # ldr literal
    if (w & 0x1F800000) == 0x12800000: return 0xFFE0001F          # movz/movn/movk imm16
    return 0xFFFFFFFF

def words(b, off, n):
    return list(struct.unpack_from('<%dI' % n, b, off))

def find(ref, ref_off, m52, before=10, after=10):
    start = ref_off - 4 * before
    pat = words(ref, start, before + after)
    masks = [mask_of(w) for w in pat]
    hits = []
    for o in range(0, len(m52) - 4 * len(pat), 4):
        ok = True
        for i, (w, m) in enumerate(zip(pat, masks)):
            if (struct.unpack_from('<I', m52, o + 4 * i)[0] & m) != (w & m):
                ok = False; break
        if ok: hits.append(o + 4 * before)
    return hits

def put(b, off, w): struct.pack_into('<I', b, off, w)
def get(b, off): return struct.unpack_from('<I', b, off)[0]

def cbz_to_b(w):
    imm19 = (w >> 5) & 0x7FFFF
    if imm19 & 0x40000: imm19 -= 1 << 19
    return 0x14000000 | (imm19 & 0x3FFFFFF)

# module, patched file offset in the reference module (from the byte diff), kind
PATCHES = [
    ('ClockDxe',          0xbb1c,  'nop'),          # bl -> nop
    ('PmicDxeLa',         0x14008, 'cbz_to_b'),     # cbz w2 -> b (skip the error path)
    ('UFSDxe',            0x16dc4, 'stub_w0_0'),    # function -> mov w0,#0 ; ret
    ('FeatureEnablerDxe', 0x2348,  'mov_x0_0'),     # blr x8 -> mov x0,#0
    ('DisplayDxe',        0x18ebc, 'stub_w0_0'),    # function -> mov w0,#0 ; ret (not used by the qrd7325 build)
]

def main():
    dev, modmap, dump, out = sys.argv[1:5]
    os.makedirs(out, exist_ok=True)
    m52_pe = {}
    for line in open(modmap):
        p = line.split()
        if len(p) >= 6 and p[0] in ('SAME', 'DIFF') and p[3] == 'PE32':
            m52_pe[p[2]] = os.path.join(dump, p[5])
    names = {'PmicDxeLa': 'PmicDxeLa', 'ClockDxe': 'ClockDxe', 'UFSDxe': 'UFSDxe', 'FeatureEnablerDxe': 'FeatureEnablerDxe', 'DisplayDxe': 'DisplayDxe'}
    for mod, roff, kind in PATCHES:
        refpath = None
        for root, _, files in os.walk(os.path.join(dev, 'Binaries')):
            if mod + '.efi' in files: refpath = os.path.join(root, mod + '.efi')
        base = {'PmicDxeLa': 'PmicDxe'}.get(mod, mod)
        src = m52_pe.get(base) or m52_pe.get(mod)
        if not refpath or not src:
            print('%-18s SKIP (reference %s, M52 %s)' % (mod, refpath, src)); continue
        ref = open(refpath, 'rb').read(); m52 = bytearray(open(src, 'rb').read())
        # widest window first; narrower ones only when the wide one finds nothing, and only a unique hit is accepted
        for before, after in ((10, 10), (8, 6), (6, 4), (5, 3)):
            hits = find(ref, roff, m52, before, after)
            if hits: break
        if len(hits) == 1 and (before, after) != (10, 10):
            print('%-18s window %d/%d instructions' % (mod, before, after))
        if len(hits) != 1:
            print('%-18s NOT PORTED: %d matches %s' % (mod, len(hits), [hex(h) for h in hits[:6]])); continue
        o = hits[0]; old = get(m52, o)
        if kind == 'nop': put(m52, o, NOP)
        elif kind == 'cbz_to_b': put(m52, o, cbz_to_b(old))
        elif kind == 'mov_x0_0': put(m52, o, MOV_X0_0)
        elif kind == 'stub_w0_0': put(m52, o, MOV_W0_0); put(m52, o + 4, RET)
        open(os.path.join(out, mod + '.efi'), 'wb').write(m52)
        print('%-18s PORTED at M52 offset 0x%x (reference 0x%x): 0x%08x -> 0x%08x  [%s]' % (mod, o, roff, old, get(m52, o), kind))

main()
