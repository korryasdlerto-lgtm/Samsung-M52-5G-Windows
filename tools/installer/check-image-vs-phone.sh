#!/bin/bash
# check-image-vs-phone.sh IMAGE.img PHONE_INVENTORY_DIR [OUT_DIR]
# MUST be run before packing any Windows install archive (lesson of 12.12.2026: 4 broken archives because
# C:\m52tcm held stale driver files while the phone ran other versions from DriverStore).
# Compares, by SHA-256, the image (mounted read-only) with what is INSTALLED on the working phone:
#   - whole Windows\System32\DriverStore\FileRepository  vs  phone-ds.sha256
#   - Windows\System32\drivers (top level)                vs  phone-drivers.sha256
#   - every package in C:\m52tcm that the scripts install (m52tcm, m52audio, gpu) vs the same package in the phone DriverStore
# PHONE_INVENTORY_DIR: phone-ds.sha256 / phone-drivers.sha256 made from the working phone in TWRP (ro mount):
#   cd /mnt/winro/Windows/System32/DriverStore && find FileRepository -type f -exec sha256sum {} +  > phone-ds.sha256
#   cd /mnt/winro/Windows/System32 && find drivers -maxdepth 1 -type f -exec sha256sum {} + > phone-drivers.sha256
# Every reported difference must be intentional (write down why) or fixed. Show the list to the owner, then pack.
set -e
IMG=$1; INV=$2; OUT=${3:-./check-out}; mkdir -p "$OUT"
M=$(mktemp -d); ntfs-3g -o ro "$IMG" "$M"; trap 'fusermount -u "$M"; rmdir "$M"' EXIT
(cd "$M/Windows/System32/DriverStore" && find FileRepository -type f -print0 | sort -z | xargs -0 sha256sum) > "$OUT/img-ds.sha256"
(cd "$M/Windows/System32" && find drivers -maxdepth 1 -type f -print0 | sort -z | xargs -0 sha256sum) > "$OUT/img-drivers.sha256"
python3 - "$INV" "$OUT" "$M" <<'PY'
import sys, os, hashlib, re
inv, out, m = sys.argv[1:4]
def load(p):
    d = {}
    for l in open(p, encoding='utf-8', errors='replace'):
        h, _, f = l.rstrip('\n').partition('  ')
        if f: d[f.lower()] = (h, f)
    return d
for name, ph, im in [('DriverStore', 'phone-ds.sha256', 'img-ds.sha256'), ('drivers', 'phone-drivers.sha256', 'img-drivers.sha256')]:
    P = load(f'{inv}/{ph}'); I = load(f'{out}/{im}')
    diff = [P[k][1] for k in P if k in I and P[k][0] != I[k][0]]
    onlyP = [P[k][1] for k in P if k not in I and not k.endswith('.pnf')]
    onlyI = [I[k][1] for k in I if k not in P]
    print(f'== {name}: phone {len(P)} image {len(I)} differ {len(diff)} only-phone(no .PNF) {len(onlyP)} only-image {len(onlyI)}')
    for x in diff: print('  DIFF', x)
    for x in onlyI: print('  ONLY-IMAGE', x)
    for x in onlyP: print('  ONLY-PHONE', x)
# packages installed by the scripts from C:\m52tcm: compare with the newest same-named package on the phone
P = load(f'{inv}/phone-ds.sha256')
def sha(p): return hashlib.sha256(open(p, 'rb').read()).hexdigest()
for pkg, src in [('m52tcm.inf', 'm52tcm'), ('m52audio.inf', 'm52tcm/m52audio'), ('qcdx7280.inf', 'm52tcm/gpu')]:
    srcdir = os.path.join(m, src)
    files = {f.lower(): f for f in os.listdir(srcdir) if os.path.isfile(os.path.join(srcdir, f))}
    dirs = sorted({k.split('/')[1] for k in P if k.startswith('filerepository/' + pkg + '_arm64_') and k.count('/') == 2})
    for d in dirs:
        print(f'== C:\\{src} vs phone DriverStore {d}')
        for k, (h, f) in sorted(P.items()):
            if not k.startswith(f'filerepository/{d}/'): continue
            b = k.rsplit('/', 1)[1]
            if b.endswith('.pnf'): continue
            if b not in files: print('  NOT-IN-IMAGE', f); continue
            hs = sha(os.path.join(srcdir, files[b]))
            print(('  same ' if hs == h else '  DIFF ') + b + ('' if hs == h else f'  phone={h[:8]} image={hs[:8]}'))
PY
