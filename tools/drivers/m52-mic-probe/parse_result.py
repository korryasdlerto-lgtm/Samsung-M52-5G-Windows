# Decodes the output of: reg query HKLM\SYSTEM\CurrentControlSet\Services\m52mic\Result   Usage: parse_result.py <text file>
import re, struct, sys
N = {0x1290C: 'state', 0x100F4: 'vote', 0x100F6: 'devote', 0x100F3: 'clock', 0x100EF: 'portcfg', 0x100E5: 'start', 0x100E6: 'stop', 0x10D92: 'memmap',
     0x10DB4: 'openrd', 0x10326: 'admopen', 0x10325: 'route', 0x10C10: 'encoder', 0x10DAA: 'run', 0x10BCD: 'close', 0x10327: 'admclose', 0x10D94: 'unmap'}
L = {'MacrosBefore': 'VA.mclk VA.fs VA.top TX.mclk TX.fs TX.swr TX.freq', 'PinsBefore': 'clk d0 d1 d2 slew', 'BusInfo': 'version master params',
     'SmmuBefore': 'idr0 idr1 matches smr s2cr sctlr ttbr0lo ttbr0hi tcr fsr far.lo far.hi',
     'BusActive': 'bank port.b0 lane.b0 port.b1 lane.b1 block1 int slaves mux0 mux1 tx0ctl tx0cfg tx0vol tx0sec2 tx0sec7 cmderr'}
L['SmmuAfter'] = L['SmmuBefore']; L['BusRecording'] = L['BusActive']
for k in ('PortRegs0', 'PortRegs1', 'Port2Regs0', 'Port2Regs1'): L[k] = 'ctrl lane hctrl block1 enable'
TOP = 'micb3 tx_ch3 tx_ch4 mode23 amicmux dp2.chen0 dp2.si0 dp2.off0 dp2.lane0 dp2.chen1 dp2.si1 dp2.off1 dp2.lane1'.split()
for n, t, v in re.findall(r'^\s+(\w+)\s+(REG_\w+)\s+(\S+)', open(sys.argv[1], encoding='utf-8', errors='replace').read(), re.M):
    if t != 'REG_BINARY': print(n, v); continue
    b = bytes.fromhex(v); w = struct.unpack('<%dI' % (len(b) // 4), b)
    if n == 'Commands':
        for i in range(0, len(w), 5): print('  %-8s send %d answer %#x: %#x %#x' % (N.get(w[i], hex(w[i])), *w[i + 1:i + 5]))
    elif n == 'DeviceIds':
        for i in range(0, len(w), 2):
            if w[i] or w[i + 1]: print('  device %d: %s' % (i // 2 + 1, (struct.pack('<I', w[i]) + struct.pack('<I', w[i + 1])[:2]).hex()))
    elif n.startswith('Codec') and n != 'CodecDevice':
        if n == 'CodecWrites': print(n, ' '.join('%04x:%02x>%02x' % (x >> 16, x >> 8 & 255, x & 255) for x in w), '(register:written>read)')
        else: print(n, ' '.join('%04x=%s' % (x >> 16, '--' if x & 0x100 else '%02x' % (x & 255)) for x in w))
    elif n == 'Loudness':
        print(n, '(per half second: rms/peak/mean/changes)')
        for k in range(0, len(w), 8): print('  %4.1f s  L %5d %5d %6d %6d   R %5d %5d %6d %6d' % (k / 16, w[k], w[k+1], struct.unpack('<i', struct.pack('<I', w[k+2]))[0], w[k+3],
                                                       w[k+4], w[k+5], struct.unpack('<i', struct.pack('<I', w[k+6]))[0], w[k+7]))
    elif n.startswith('Top'):
        print(n, ' '.join('%s=%s' % (t, '--' if x & 0x100 else '%02x' % (x & 255)) for t, x in zip(TOP, w)),
              ' '.join('%s=%#x' % p for p in zip('port2.b0 lane2.b0 port2.b1 lane2.b1 mux1 mux1b tx1ctl tx1cfg tx1vol'.split(), w[len(TOP):])))
    elif n.startswith('ResetPin'): print(n, 'config %#x, output %d, input %d' % (w[0], w[1] >> 1 & 1, w[1] & 1))
    elif n in L: print(n, ' '.join('%s=%#x' % p for p in zip(L[n].split(), w)))
    elif n.startswith('Bus'): print(n, 'running %d interrupts %#x fifo %#x devices %#x bank %d cmderr %d' % (w[0] & 1, *w[1:]))
    else: print(n, b.hex())
