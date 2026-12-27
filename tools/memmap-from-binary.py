# M52 Windows port: turn a memory map extracted from a built UEFI (extract-memmap.py output) back into PlatformMemoryMapLib.c source,
# applying the M52 changes. Used for test3: the map of the working Galaxy A52s 5G UEFI (UEFI_SB-v1.0.3) + regions the M52 must keep reserved.
import sys
HOB = {0: 'NoHob', 1: 'AddMem', 2: 'AddDev', 3: 'HobOnlyNoCacheSetting'}
RT = {0: 'SYS_MEM', 1: 'MMAP_IO', 5: 'MEM_RES'}
RA = {0x703c07: 'SYS_MEM_CAP', 0x400: 'UNCACHEABLE', 0x800: 'WRITE_COMBINEABLE', 0x2: 'INITIALIZED'}
MT = {0: 'Reserv', 4: 'BsData', 6: 'RtData', 7: 'Conv', 0xb: 'MmIO'}
AA = {0: 'UNCACHED_UNBUFFERED_XN', 1: 'WRITE_BACK_XN', 5: 'WRITE_THROUGH_XN', 6: 'NS_DEVICE'}
rows = []
for l in open(sys.argv[1]):
    if l.startswith('#') or not l.strip(): continue
    name = l[:20].strip(); p = l[20:].split()
    addr, length = int(p[0], 16), int(p[1], 16); hob, rt, ra, mt, aa = (int(x, 16) for x in p[4:9])
    rows.append([name, addr, length, HOB[hob], RT[rt], RA[ra], MT[mt], AA[aa], ''])

RES = ['MEM_RES', 'UNCACHEABLE', 'Reserv', 'UNCACHED_UNBUFFERED_XN']
SYSRES = ['SYS_MEM', 'SYS_MEM_CAP', 'Reserv', 'WRITE_BACK_XN']
CONV = ['SYS_MEM', 'SYS_MEM_CAP', 'Conv', 'WRITE_BACK_XN']
out = []
for r in rows:
    n, a, ln = r[0], r[1], r[2]
    if n == 'APSS' and a == 0x808FF000:          # M52: sec-apps@808ff000 is no-map
        out.append(['SEC APPS', a, ln, 'AddMem'] + RES + ['M52: sec-apps (no-map)']); continue
    if n == 'HLOS3' and a == 0x82710000:         # M52: cdsp-secure-heap is 0x81800000-0x83600000
        out.append(['CDSP Heap M52', a, ln, 'AddMem'] + SYSRES + ['M52: rest of cdsp-secure-heap (to 0x83600000)']); continue
    if n == 'APSS Ext' and a == 0xE3400000:      # M52: Samsung SOD Test starts at 0xE4000000
        out.append(['APSS Ext', a, 0xE4000000 - a, 'AddMem'] + CONV + ['M52: ends where SOD Test starts']); continue
    if n == 'RAM Partition' and a == 0xE4B00000:  # A52s: one block up to 0x180000000; M52: Samsung regions inside
        top = a + ln
        out += [['SOD Test', 0xE4000000, 0x08100000, 'AddMem'] + SYSRES + ['M52: Samsung (uefiplat.cfg)'],
                ['RAM Partition', 0xEC100000, 0xF0000000 - 0xEC100000, 'AddMem'] + CONV + [''],
                ['SEC Debug', 0xF0000000, 0x00900000, 'AddMem'] + SYSRES + ['M52: Samsung (uefiplat.cfg)'],
                ['RAM Partition', 0xF0900000, 0xF0B00000 - 0xF0900000, 'AddMem'] + CONV + [''],
                ['Stock ramoops', 0xF0B00000, 0x00100000, 'AddMem'] + SYSRES + ['M52: stock ramoops (TWRP / Samsung)'],
                ['RAM Partition', 0xF0C00000, top - 0xF0C00000, 'AddMem'] + CONV + ['top as on the A52s (0x180000000); the 6 GB M52 has RAM up to 0x200000000']]
        continue
    out.append(r)

print('''#include <Library/BaseLib.h>
#include <Library/PlatformMemoryMapLib.h>

/*
 * Samsung Galaxy M52 5G (SM-M526B / SM-M526BR, m52xq) - test3.
 * Base: the memory map of the working Galaxy A52s 5G UEFI (woa-a52s release UEFI_SB-v1.0.3, read out of its PrePi module with
 * extract-memmap.py and turned back into source with memmap-from-binary.py), the same SoC and the same Samsung boot chain.
 * test1/test2 used the qcom-qrd7325 layout (SEC heap / stack / page tables at 0x9F500000) and hung before any output.
 * Changes for the M52 (only more reserved memory): sec-apps 0x808FF000, cdsp-secure-heap up to 0x83600000, Samsung SOD Test,
 * SEC Debug, stock ramoops. Generated - edit memmap-from-binary.py, not this file.
 */
static ARM_MEMORY_REGION_DESCRIPTOR_EX gDeviceMemoryDescriptorEx[] = {
    /* Name               Address     Length      HobOption        ResourceAttribute    ArmAttributes
                                                          ResourceType          MemoryType */''')
for n, a, ln, hob, rt, ra, mt, aa, c in out:
    s = '    { %-20s 0x%08X, 0x%08X, %s, %s, %s, %s, %s },' % ('"%s",' % n, a, ln, hob, rt, ra, mt, aa)
    print(s + ('   /* %s */' % c if c else ''))
print('''
    /* Terminator for MMU */
    {"Terminator", 0, 0, 0, 0, 0, 0, 0}};

ARM_MEMORY_REGION_DESCRIPTOR_EX *GetPlatformMemoryMap()
{
  return gDeviceMemoryDescriptorEx;
}''')
