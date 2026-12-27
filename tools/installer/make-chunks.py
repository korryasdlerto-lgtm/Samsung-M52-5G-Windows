# M52 Windows port: cut the allocated part of win.img (NTFS $Bitmap, rounded to 1 MiB) and the whole esp.img into files of at most 2 GiB for the
# TWRP zip, with a list "file partition offset-MiB size-MiB md5".   usage: make-chunks.py <win.img> <bitmap.bin> <esp.img> <out dir>
import hashlib, os, re, sys
win, bm, esp, out = sys.argv[1:5]; M = 1 << 20; MAX = 2048
b = open(bm, 'rb').read(); n = os.path.getsize(win) // M
mib = sorted({i // 32 for i in range(len(b)) if b[i]})      # 32 bitmap bytes = 256 clusters = 1 MiB
runs = []
for m in mib:
    if runs and m - runs[-1][1] <= 8: runs[-1][1] = m + 1    # gaps up to 8 MiB are written too
    else: runs.append([m, m + 1])
os.makedirs(out, exist_ok=True); lst = []
def cut(src, part, a, size, k):
    name = '%s-%02d' % (part, k); h = hashlib.md5(); f = open(src, 'rb'); f.seek(a * M); o = open(os.path.join(out, name), 'wb')
    for _ in range(size):
        d = f.read(M); assert len(d) == M; h.update(d); o.write(d)
    o.close(); lst.append('%s %s %d %d %s' % (name, part, a, size, h.hexdigest())); print(lst[-1], flush=True)
assert os.path.getsize(win) % M == 0 and os.path.getsize(esp) % M == 0
cut(esp, 'esp', 0, os.path.getsize(esp) // M, 0); k = 0
for s, e in runs:
    while s < e:
        c = min(MAX, e - s); cut(win, 'win', s, c, k); s += c; k += 1
open(os.path.join(out, 'list'), 'w').write('\n'.join(lst) + '\n')
