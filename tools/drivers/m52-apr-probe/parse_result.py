# Decodes the results of m52apr. Usage: reg query HKLM\SYSTEM\CurrentControlSet\Services\m52apr\Result > r.txt; parse_result.py r.txt
import re, struct, sys
SVC = {3: 'CORE', 4: 'AFE', 5: 'VSM', 6: 'VPM', 7: 'ASM', 8: 'ADM', 9: 'MVM', 10: 'CVS', 11: 'CVP', 12: 'USM', 13: 'LSM'}
STAGE = {1: 'looking for GLINK', 2: 'GLINK found', 3: 'opening the channel', 4: 'waiting for the connection', 5: 'asking for the state', 6: 'asking for the versions', 7: 'asking for the versions, old command',
         90: 'open refused', 91: 'ADSP did not connect', 92: 'ADSP closed the channel', 100: 'finished'}
v = {m[1]: (int(m[3], 16) if m[2] == 'DWORD' else bytes.fromhex(m[3])) for m in re.finditer(r'^\s+(\w+)\s+REG_(DWORD|BINARY)\s+(?:0x)?([0-9A-Fa-f]*)', open(sys.argv[1], encoding='latin1').read(), re.M)}
for k, x in v.items():
    if isinstance(x, int): print(k, hex(x), STAGE.get(x, '') if k == 'Stage' else '')
for k in ('State', 'FwkVersion', 'Versions'):
    if k in v: print(k, 'send %d, answer %#x, payload %#x %#x' % struct.unpack('<iIII', v[k]))
for i in range(min(v.get('RxCount', 0), 16)):
    d = v.get('Rx%02d' % i, b'')
    if len(d) < 20: print(i, 'short', d.hex()); continue
    f, n, ss, sd, _, ds, dd, _, tok, op = struct.unpack_from('<HHBBHBBHII', d); p = d[(f >> 4 & 15) * 4:]; w = struct.unpack('<%dI' % (len(p) // 4), p[:len(p) // 4 * 4])
    print('Rx%02d from domain %d service %s token %#x opcode %#x size %d' % (i, sd, SVC.get(ss, ss), tok, op, n))
    if op == 0x110E8 and len(w) > 1: print('   result for %#x: %d%s' % (w[0], w[1], ' (unsupported)' if w[1] == 3 else ''))
    elif op == 0x1290D and w: print('   ADSP audio state:', w[0], '(ready)' if w[0] else '(not ready)')
    elif op == 0x1292D and len(w) > 4: print('   build', w[:4]); [print('   %s: API %d.%d' % (SVC.get(w[j], w[j]), w[j + 1], w[j + 2])) for j in range(5, min(5 + 3 * w[4], len(w) - 2), 3)]
    elif op == 0x12906 and len(w) > 1: print('   build %#x' % w[0]); [print('   %s: version %#x' % (SVC.get(w[j], w[j]), w[j + 1])) for j in range(2, min(2 + 2 * w[1], len(w) - 1), 2)]
    else: print('  ', p.hex())
