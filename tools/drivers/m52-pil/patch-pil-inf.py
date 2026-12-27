#!/usr/bin/env python3
"""patch-pil-inf.py: writes the M52 PIL memory layout into the two A52s extension INFs (UTF-16 LE with BOM), so Windows Setup
already installs the PIL device with the values of the working M52 install (UEFI with MPSS_EFS at 0x9C900000).
Usage: patch-pil-inf.py <A52s_pilext.inf> <A52s_subsys_ext.inf>      (both files are changed in place; keep the originals)
Afterwards: new catalogs with make_cat_when.py (M52_CAT_TIME=240101000000Z) and osslsigncode -time 1704067200 (cert valid from 2020)."""
import re, sys

def patch(p, reps, note):
    s = open(p, 'rb').read().decode('utf-16')
    if 'M52' in s.split('[Version]')[0]: sys.exit('already patched: ' + p)
    for old, new in reps:
        n = len(re.findall(old, s, re.M)); assert n == 1, (p, old, n)
        s = re.sub(old, new, s, flags=re.M)
    s = s.replace('[Version]', note + '\r\n[Version]', 1)
    open(p, 'wb').write(b'\xff\xfe' + s.encode('utf-16-le'))
    print('patched', p)

patch(sys.argv[1], [
    (r'^(HKR, SubsystemLoad\\ADSP, MemoryAddress, %REG_DWORD%, )0x84700000', r'\g<1>0x86700000'),
    (r'^(HKR, SubsystemLoad\\VENUS, MemoryAddress,\s+%REG_DWORD%, )0x8AD00000', r'\g<1>0x8B200000'),
    (r'^(HKR, SubsystemLoad\\EVA, MemoryAddress,\s+%REG_DWORD%, )0x8B200000', r'\g<1>0x9CD00000'),
    (r'^(HKR, SubsystemLoad\\DHMS, MemoryAddress,\s+%REG_DWORD%, )0x9C700000', r'\g<1>0x9D200000'),
    (r'^(HKR, PilConfig, HypProtectionEnabled,\s+%REG_DWORD%, )1', r'\g<1>0'),
    (r'^(HKR, PilConfig, DoNotReturnMemoryToHLOS, %REG_DWORD%, )0', r'\g<1>1'),
], '; M52 (Samsung Galaxy M52 5G, UEFI with MPSS_EFS at 0x9C900000): ADSP 0x86700000, VENUS 0x8B200000, EVA 0x9CD00000, DHMS 0x9D200000, HypProtectionEnabled 0, DoNotReturnMemoryToHLOS 1 (values of the working M52 install). Re-signed: m52 Test Signing 3.')
patch(sys.argv[2], [
    (r'^(HKR, QSM\\DHMSS, "MemClientInfo", %REG_MULTI_SZ%, "Diag", "\{00000000-0000-0000-0000-000000000000\}", "0", )"0x9C700000"', r'\g<1>"0x9D200000"'),
], '; M52: QSM DHMSS Diag MemClientInfo 0x9D200000 (same as DHMS in A52s_pilext.inf, values of the working M52 install). Re-signed: m52 Test Signing 3.')
