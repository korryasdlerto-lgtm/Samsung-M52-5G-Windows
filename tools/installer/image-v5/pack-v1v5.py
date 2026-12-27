#!/usr/bin/env python3
"""pack-v1v1.py: builds windows11-arm64-m52xq-install-v1-v1.zip. Copy of pack-v4.py; update-binary = tools/installer/update-binary-v2 (file argument), plus the "banner" file.
Windows parts = every MiB that holds allocated NTFS clusters (from $Bitmap), small gaps merged, parts <= 2048 MiB.
ESP = whole 512 MiB image. boot = UEFI v8, dtbo = Windows dtbo. Nothing is written outside the output file."""
import hashlib, struct, subprocess, sys, zipfile, os
IMG, ESP, BOOT, DTBO, V3, OUT, UB, BANNER = sys.argv[1:9]
MiB = 1 << 20
b = open(IMG, 'rb').read(512); bps = struct.unpack_from('<H', b, 11)[0]; cs = bps * b[13]
total = struct.unpack_from('<Q', b, 40)[0]
bm = subprocess.run(['ntfscat', IMG, '$Bitmap'], capture_output=True, check=True).stdout
per = MiB // cs; nmib = (total * bps) // MiB
used = [m for m in range(nmib + 1) if any(bm[m * per // 8:((m + 1) * per + 7) // 8])]
ranges = []
for m in used:
    if ranges and m - ranges[-1][1] <= 65: ranges[-1][1] = m
    else: ranges.append([m, m])
parts = []
for a, e in ranges:
    while a <= e:
        n = min(2048, e - a + 1); parts.append((a, n)); a += n
size_mib = os.path.getsize(IMG) // MiB
assert all(a + n <= size_mib for a, n in parts)
print('parts', len(parts), 'MiB', sum(n for _, n in parts))
v3 = zipfile.ZipFile(V3)
zf = open(OUT, 'xb')
with zipfile.ZipFile(zf, 'w', compression=zipfile.ZIP_DEFLATED, compresslevel=6, allowZip64=True) as z:
    ubi = zipfile.ZipInfo('META-INF/com/google/android/update-binary', date_time=(2026, 12, 12, 12, 0, 0)); ubi.external_attr = 0o100755 << 16
    ubi.compress_type = zipfile.ZIP_DEFLATED; z.writestr(ubi, open(UB, 'rb').read())
    bi = zipfile.ZipInfo('banner', date_time=(2026, 12, 12, 12, 0, 0)); bi.external_attr = 0o100644 << 16
    bi.compress_type = zipfile.ZIP_DEFLATED; z.writestr(bi, open(BANNER, 'rb').read())
    for name in ('META-INF/com/google/android/updater-script', 'mode', 'm52gpt'):
        src = v3.getinfo(name); data = v3.read(name)
        info = zipfile.ZipInfo(name, date_time=src.date_time); info.external_attr = src.external_attr
        info.compress_type = zipfile.ZIP_DEFLATED; z.writestr(info, data)
    assert v3.read('mode') == b'install\n', v3.read('mode')
    z.write(BOOT, 'boot.img'); z.write(DTBO, 'dtbo.img')
    lst = []
    def add(name, path, part, off, n):
        h = hashlib.md5()
        with open(path, 'rb') as f, z.open('data/' + name, 'w', force_zip64=True) as o:
            f.seek(off * MiB)
            for i in range(n):
                blk = f.read(MiB); assert len(blk) == MiB; h.update(blk); o.write(blk)
                if i % 64 == 63:  # drop page cache so the build does not starve the desktop (oomd killed VS Code once)
                    os.posix_fadvise(f.fileno(), 0, 0, os.POSIX_FADV_DONTNEED)
                    zf.flush(); os.fsync(zf.fileno()); os.posix_fadvise(zf.fileno(), 0, 0, os.POSIX_FADV_DONTNEED)
        lst.append(f'{name} {part} {off} {n} {h.hexdigest()}'); print(lst[-1], flush=True)
    add('esp-00', ESP, 'esp', 0, os.path.getsize(ESP) // MiB)
    for i, (a, n) in enumerate(parts): add('win-%02d' % i, IMG, 'win', a, n)
    z.writestr('list', '\n'.join(lst) + '\n')
zf.close(); print('done', OUT)
