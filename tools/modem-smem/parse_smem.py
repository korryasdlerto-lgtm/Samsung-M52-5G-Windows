#!/usr/bin/env python3
"""Print the crash strings (SMEM items 421 modem, 423 ADSP, 626 WPSS) from a WinDbg '!dd 80901000' log."""
import re, struct, sys
mem = {}
for l in open(sys.argv[1], encoding='utf-8', errors='replace'):
    m = re.match(r'^#\s*([0-9a-f]{8})\s+((?:[0-9a-f]{8}\s*){1,4})$', l.strip())
    if m:
        for i, w in enumerate(m[2].split()): mem[int(m[1], 16) + 4 * i] = int(w, 16)
print('read', 4 * len(mem), 'bytes')
for it, name in ((421, 'modem'), (423, 'ADSP'), (626, 'WPSS')):
    hit = [a for a in mem if mem[a] == (it << 16 | 0xa5a5)]
    if not hit: print(name, 'item', it, 'not found')
    for a in hit:
        d = a + 16 + (mem.get(a + 8, 0) >> 16); n = min(mem.get(a + 4, 0), 256)
        print(name, 'item', it, hex(d), b''.join(struct.pack('<I', mem.get(d + i, 0)) for i in range(0, n, 4)).split(b'\0')[0].decode('latin1'))
