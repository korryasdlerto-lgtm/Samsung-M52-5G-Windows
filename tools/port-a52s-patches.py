# M52 Windows port: carry the byte patches of the working Galaxy A52s 5G UEFI (woa-a52s UEFI_SB-v1.0.3) over to the M52 modules.
#
# 54 Qualcomm DXE modules inside the A52s UEFI are byte-identical to the stock modules of the M52 (M526BRXXS7CYE1 xbl), i.e. the
# same Qualcomm build. For a module the A52s team patched, the stock M52 module + the bytes that differ = the A52s module.
# Only same-size modules with small patches (few short regions) are taken - big differences mean another build, not a patch.
#
# usage: python3 port-a52s-patches.py <A52s FD dump> <M52 xbl dump> <out dir> Module [Module ...]
import glob, hashlib, os, sys

def idx(root):
    r = {}
    for d in glob.glob(os.path.join(root, '**', 'file-*'), recursive=True):
        ui = glob.glob(os.path.join(d, '*.ui'))
        if not ui: continue
        n = open(ui[0], 'rb').read().decode('utf-16-le', 'ignore').strip('\0')
        pe = glob.glob(os.path.join(d, '*.pe')) + glob.glob(os.path.join(d, '*.te'))
        if pe: r[n] = pe[0]
    return r

a52s, m52 = idx(sys.argv[1]), idx(sys.argv[2])
out = sys.argv[3]; os.makedirs(out, exist_ok=True)
for n in sys.argv[4:]:
    x = open(a52s[n], 'rb').read(); y = bytearray(open(m52[n], 'rb').read())
    if len(x) != len(y): sys.exit('%s: sizes differ' % n)
    diff = [i for i in range(len(x)) if x[i] != y[i]]
    if len(diff) > 64: sys.exit('%s: %d bytes differ - not a patch' % (n, len(diff)))
    for i in diff: y[i] = x[i]
    open(os.path.join(out, n + '.efi'), 'wb').write(y)
    print('%-18s %d bytes patched -> %s (= A52s module: %s)' % (n, len(diff), hashlib.md5(y).hexdigest()[:12], bytes(y) == x))
