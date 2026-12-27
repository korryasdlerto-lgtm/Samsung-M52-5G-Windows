# Decodes the output of: reg query HKLM\SYSTEM\CurrentControlSet\Services\m52ear\Result   Usage: parse_result.py <text file>
import re, struct, sys
N = {0x1290C: 'state', 0x100F4: 'vote', 0x100F6: 'devote', 0x100F3: 'clock', 0x100EF: 'portcfg', 0x100E5: 'start', 0x100E6: 'stop', 0x10D92: 'memmap',
     0x10DB3: 'openwr', 0x10326: 'admopen', 0x10325: 'route', 0x10D98: 'format', 0x10DAA: 'run', 0x10BCD: 'close', 0x10327: 'admclose', 0x10D94: 'unmap'}
L = {'MacrosBefore': 'VA.mclk VA.fs VA.top TX.mclk TX.fs TX.swr TX.freq RX.mclk RX.fs RX.swr', 'PinsBefore': 'tx.clk tx.d0 tx.d1 tx.d2 rx.clk rx.d0 rx.d1 slew',
     'BusInfo': 'version master params', 'RxBusInfo': 'version master params',
     'SmmuBefore': 'idr0 idr1 matches smr s2cr sctlr ttbr0lo ttbr0hi tcr fsr far.lo far.hi',
     'RxMasterActive': 'bank p1.ctrl.b0 p1.ctrl.b1 p1.lane.b0 p1.lane.b1 p1.block1 p2.ctrl.b0 p2.ctrl.b1 p2.hctrl.b0 p2.hctrl.b1 p2.block1 p2.block3.b0 p2.block3.b1 int slaves cmderr'}
L['SmmuAfter'] = L['SmmuBefore']; L['RxMasterPlaying'] = L['RxMasterActive']
for k in ('RxPort1Bank0', 'RxPort1Bank1', 'RxPort2Bank0', 'RxPort2Bank1'): L[k] = 'ctrl lane hctrl block1 block3 enable bank'
for n, t, v in re.findall(r'^\s+(\w+)\s+(REG_\w+)\s+(\S+)', open(sys.argv[1], encoding='utf-8', errors='replace').read(), re.M):
    if t != 'REG_BINARY': print(n, v); continue
    b = bytes.fromhex(v); w = struct.unpack('<%dI' % (len(b) // 4), b)
    if n == 'Commands':
        for i in range(0, len(w), 5): print('  %-8s send %d answer %#x: %#x %#x' % (N.get(w[i], hex(w[i])), *w[i + 1:i + 5]))
    elif n.endswith('DeviceIds'):
        for i in range(0, len(w), 2):
            if w[i] or w[i + 1]: print(n, 'device %d: %s' % (i // 2 + 1, (struct.pack('<I', w[i]) + struct.pack('<I', w[i + 1])[:2]).hex()))
    elif n == 'CodecWrites':
        print(n, '(register:written>read, R = RX device)')
        print(' ', ' '.join('%s%04x:%02x>%02x' % ('R' if x >> 31 else '', x >> 16 & 0x7FFF, x >> 8 & 255, x & 255) for x in w))
    elif n.startswith(('Codec', 'RxDevice', 'RxMacro')) and n not in ('CodecDevice', 'RxDeviceStatus', 'RxDevicePolls'):
        if n.startswith('RxMacro'): print(n, ' '.join('%03x=%02x' % (x >> 16, x & 0xFFFF) for x in w))
        else: print(n, ' '.join('%04x=%s' % (x >> 16, '--' if x & 0x100 else '%02x' % (x & 255)) for x in w))
    elif n.startswith('ResetPin'): print(n, 'config %#x, output %d, input %d' % (w[0], w[1] >> 1 & 1, w[1] & 1))
    elif n in L: print(n, ' '.join('%s=%#x' % p for p in zip(L[n].split(), w)))
    elif 'Bus' in n: print(n, 'running %d interrupts %#x fifo %#x devices %#x bank %d cmderr %d' % (w[0] & 1, *w[1:]))
    else: print(n, b.hex())
