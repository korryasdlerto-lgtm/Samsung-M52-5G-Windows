#!/usr/bin/env python3
# M52: move MPSS_EFS (RemoteFS shared buffer, ACPI RMTB/RMTX) to the stock M52 rmtfs region 0x9C900000/0x280000.
# usage: python3 patch-efs.py <path to PlatformMemoryMapLib.c>   (makes <file>.before-efs backup)
import sys, re, shutil
p = sys.argv[1]
s = open(p, encoding='utf-8', newline='').read()
old_pil = re.search(r'^(\s*)\{ "PIL Reserved",\s*0x84700000, 0x19500000, AddMem, MEM_RES, UNCACHEABLE, Reserv, UNCACHED_UNBUFFERED_XN \},[^\n]*$', s, re.M)
old_efs = re.search(r'^(\s*)\{ "MPSS_EFS",\s*0xA0800000, 0x00300000, AddMem, SYS_MEM, SYS_MEM_CAP, Reserv, UNCACHED_UNBUFFERED_XN \},[^\n]*$', s, re.M)
if 'EFS A52s old' in s: sys.exit('ALREADY_PATCHED')
if not old_pil or not old_efs: sys.exit('PATTERN_NOT_FOUND pil=%s efs=%s' % (bool(old_pil), bool(old_efs)))
ind = old_pil.group(1)
new_pil = (ind + '{ "PIL Reserved",      0x84700000, 0x18200000, AddMem, MEM_RES, UNCACHEABLE, Reserv, UNCACHED_UNBUFFERED_XN },   /* M52: split for MPSS_EFS */\n'
         + ind + '{ "MPSS_EFS",          0x9C900000, 0x00280000, AddMem, SYS_MEM, SYS_MEM_CAP, Reserv, UNCACHED_UNBUFFERED_XN },   /* M52: stock rmtfs@9c900000 */\n'
         + ind + '{ "PIL Reserved 2",    0x9CB80000, 0x01080000, AddMem, MEM_RES, UNCACHEABLE, Reserv, UNCACHED_UNBUFFERED_XN },   /* M52: rest of PIL Reserved */')
new_efs = old_efs.group(1) + '{ "EFS A52s old",      0xA0800000, 0x00300000, AddMem, SYS_MEM, SYS_MEM_CAP, Reserv, UNCACHED_UNBUFFERED_XN },   /* M52: was MPSS_EFS (A52s) */'
shutil.copy(p, p + '.before-efs')
s = s[:old_efs.start()] + new_efs + s[old_efs.end():]
s = s.replace(old_pil.group(0), new_pil)
open(p, 'w', encoding='utf-8', newline='').write(s)
assert s.count('"MPSS_EFS"') == 1 and '0x9C900000, 0x00280000' in s
print('PATCHED_OK'); [print(l) for l in s.splitlines() if re.search(r'PIL Reserved|MPSS_EFS|EFS A52s', l)]
