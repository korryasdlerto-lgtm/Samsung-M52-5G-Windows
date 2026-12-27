# Decodes the output of: reg query HKLM\SYSTEM\CurrentControlSet\Services\m52melody\Result   Usage: parse_result.py <text file>
import re, struct, sys
N = {0x1290C: 'state', 0x100F4: 'vote', 0x100F6: 'devote', 0x100F3: 'clock', 0x100EF: 'port config', 0x100E5: 'port start', 0x100E6: 'port stop', 0x10D92: 'memory map', 0x10D94: 'memory unmap',
     0x10DB3: 'stream open', 0x10326: 'device open', 0x10327: 'device close', 0x10325: 'route', 0x10D98: 'format', 0x10DAA: 'run', 0x10BCD: 'stream close'}
for n, t, v in re.findall(r'^\s+(\w+)\s+(REG_\w+)\s+(\S+)', open(sys.argv[1], encoding='utf-8', errors='replace').read(), re.M):
    if t != 'REG_BINARY': print(n, v); continue
    b = bytes.fromhex(v); w = struct.unpack('<%dI' % (len(b) // 4), b[:len(b) // 4 * 4])
    if n == 'Commands':
        for i in range(0, len(w), 5): print('  %-12s send %d answer %#x: %#x %#x' % (N.get(w[i], hex(w[i])), *w[i + 1:i + 5]))
    elif n.startswith('Pins'): print(n, ' '.join('%#x' % x for x in w))
    elif n == 'Connection': pass
    elif n == 'DoneMs': print(n, *w); print('    step', *(y - x for x, y in zip(w, w[1:])))
    elif n.startswith('Smmu'): print(n, ' '.join('%s=%x' % x for x in zip(('IDR0', 'IDR1', 'matches', 'SMR', 'S2CR', 'SCTLR', 'TTBR0lo', 'TTBR0hi', 'TCR', 'FSR', 'FARlo', 'FARhi'), w)))
    else:
        r = {x >> 24: None if x >> 16 & 255 else x & 0xFFFF for x in w}; print(n, ' '.join('%02x=%s' % (k, 'error' if y is None else '%04x' % y) for k, y in r.items()))
        g = lambda k, bit: '?' if r.get(k) is None else r[k] >> bit & 1
        print('    clocks %s, TDM error %s, output stage %s, silence at input %s' % (g(0x10, 6), g(0x10, 10), g(0x11, 14), g(0x6E, 2)))
