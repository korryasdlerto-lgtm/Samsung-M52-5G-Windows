# Decodes the output of: reg query HKLM\SYSTEM\CurrentControlSet\Services\m52codec\Result   Usage: parse_result.py <text file>
import re, struct, sys
N = {0x1290C: 'state', 0x100F4: 'vote', 0x100F6: 'devote', 0x100F3: 'clock'}
L = {'MacrosBefore': 'VA.mclk VA.fs VA.top TX.mclk TX.fs TX.swr TX.freq', 'PinsBefore': 'clk d0 d1 d2 slew', 'BusInfo': 'version master params'}
L['MacrosActive'] = L['MacrosBefore']; L['PinsActive'] = L['PinsBefore']
for n, t, v in re.findall(r'^\s+(\w+)\s+(REG_\w+)\s+(\S+)', open(sys.argv[1], encoding='utf-8', errors='replace').read(), re.M):
    if t != 'REG_BINARY': print(n, v); continue
    b = bytes.fromhex(v); w = struct.unpack('<%dI' % (len(b) // 4), b)
    if n == 'Commands':
        for i in range(0, len(w), 5): print('  %-7s send %d answer %#x: %#x %#x' % (N.get(w[i], hex(w[i])), *w[i + 1:i + 5]))
    elif n == 'DeviceIds':
        for i in range(0, len(w), 2):
            if w[i] or w[i + 1]: print('  device %d: %s' % (i // 2 + 1, (struct.pack('<I', w[i]) + struct.pack('<I', w[i + 1])[:2]).hex()))
    elif n == 'CodecRegisters': print(n, ' '.join('%04x=%02x' % (x >> 16, x & 255) for x in w))
    elif n.startswith('ResetPin'): print(n, 'config %#x, output %d, input %d' % (w[0], w[1] >> 1 & 1, w[1] & 1))
    elif n.startswith('Bus') and n != 'BusInfo' or n == 'ReadFailed': print(n, 'running %d interrupts %#x fifo %#x devices %#x' % (w[0] & 1, *w[1:]))
    else: print(n, ' '.join('%s=%#x' % p for p in zip(L[n].split(), w)))
