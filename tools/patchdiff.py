# M52 Windows port: instructions around a byte patch of an AArch64 EFI module (original vs patched), via llvm-mc
# usage: python3 patchdiff.py orig.efi patched.efi <file offset hex>   (in these modules file offset == RVA for .text)
import subprocess, sys
off = int(sys.argv[3], 16) & ~3
for path in sys.argv[1:3]:
    d = open(path, 'rb').read()
    start = off - 24
    words = d[start:start + 52]
    txt = ' '.join('0x%02x' % b for b in words)
    r = subprocess.run(['llvm-mc-14', '--disassemble', '-triple=aarch64'], input=txt, capture_output=True, text=True)
    ins = [l.strip() for l in r.stdout.splitlines() if l.strip() and not l.strip().startswith('.')]
    print('==', path)
    for i, l in enumerate(ins):
        a = start + 4 * i
        print('  %s0x%05x  %s' % ('>>' if a == off or a == off + 4 else '  ', a, l))
