# M52 Windows port: create KodiakPkg/Device/samsung-m52xq in mu_aloha_platforms from the reference device qcom-qrd7325 and the
# DXE modules of the M52's own boot firmware (xbl.elf of M526B, dumped by parse-xbl-fv.py).
#
#  - every module of qcom-qrd7325/Binaries keeps its path and file names (so the .inc files still point at it), but its .efi /
#    .te / .depex / raw content comes from the M52 module with the same FILE_GUID (or the same name when Samsung changed the
#    GUID); the INF gets the M52 GUID; a missing M52 depex becomes an explicit TRUE depex (06 08);
#  - the 4 Qualcomm charger modules the M52 does not have (Samsung SM5714 charger) are removed from the .inc files;
#  - PatchedBinaries: ClockDxe / UFSDxe / FeatureEnablerDxe / DisplayDxe from port-patches.py; PmicDxeLa, ButtonsDxe and
#    UsbConfigDxe = the unpatched M52 modules (the M52 PmicDxe has no "external I2C PMIC" check to skip);
#  - the platform-wide QcomPkg/PatchedBinaries/ClockDxe.inf is replaced by the device's PatchedBinaries/ClockDxe.inf;
#  - RawFiles (uefiplat.cfg, uefipil.cfg, BDS_Menu.cfg, logo, panels, ...) from the M52 firmware;
#  - memory map, PCDs: written by hand; DTBs: Android = the stock M52 DTBs that ABL checks (base DTB of the stock vendor_boot +
#    the 5 board overlays of the stock dtbo.img), Linux = the mainline M52 DTB (files in device-files/ next to this script).
#
#  - test10 (2026-11-23, boots): ClockDxe = the STOCK M52 module (the qcom-qrd7325 'bl -> nop' patch made PmicDxe crash the AOP);
#    UFSDxe / QcomWDogDxe / UsbConfigDxe / FeatureEnablerDxe = stock M52 module + the byte patches of the A52s UEFI
#    (port-a52s-patches.py output dir, 6th argument).
#
# usage: python3 make-m52xq-device.py <mu_aloha_platforms> <module-map.txt> <xbl dump dir> <patched dir> <device-files dir> <a52s-patched dir>
import glob, os, re, shutil, sys

MU, MODMAP, DUMP, PATCHED, FILES, A52S = sys.argv[1:7]
KP = os.path.join(MU, 'Platforms', 'KodiakPkg', 'Device')
REF = os.path.join(KP, 'qcom-qrd7325')
DEV = os.path.join(KP, 'samsung-m52xq')
MISSING = ['QcomChargerApp', 'ChargerExDxe', 'PmicGlinkDxe', 'QcomChargerDxeLA']

if os.path.exists(DEV):
    sys.exit('%s exists: remove it first' % DEV)
shutil.copytree(REF, DEV, ignore=lambda d, names: [n for n in names if n.endswith('.dtb')])   # DTBs of the M52 below

# ---- M52 module index: GUID / name -> dump directory
m52_dir = {}; m52_byname = {}
for d in glob.glob(os.path.join(DUMP, '**', 'file-*'), recursive=True):
    if not os.path.isdir(d): continue
    guid = os.path.basename(d)[5:].upper(); m52_dir[guid] = d
    for ui in glob.glob(os.path.join(d, '*.ui')):
        m52_byname[open(ui, 'rb').read().decode('utf-16-le', 'ignore').strip('\0')] = (guid, d)
PAT = {'PE32': '*.pe', 'TE': '*.te', 'DXE_DEPEX': '*.depex', 'PEI_DEPEX': '*.depex', 'RAW': '*.raw', 'BIN': '*.raw'}

def m52_module(bn, guid):
    if guid in m52_dir: return guid, m52_dir[guid]
    return m52_byname.get(bn, (None, None))

def rewrite_inf(inf, guid_new, drop_kinds):
    t = open(inf, errors='ignore').read()
    t = re.sub(r'(FILE_GUID\s*=\s*)\S+', lambda m: m.group(1) + guid_new, t, count=1)
    for k in drop_kinds:
        if '->' in k: continue
        t = re.sub(r'^\s*%s\|[^\n]*\n' % k, '', t, flags=re.M)
    t = t.replace('# AUTOGEN ENDS', '# M52XQ: binaries from M526BXXS7CYE1 xbl.elf (make-m52xq-device.py)\n# AUTOGEN ENDS', 1)
    open(inf, 'w').write(t)

def fill(inf, src_dir, guid_new, efi_override=None):
    t = open(inf, errors='ignore').read()
    drop = []
    for kind, fn in re.findall(r'^\s*(\w+)\|([^|\s]+)', t, re.M):
        dst = os.path.join(os.path.dirname(inf), fn)
        if kind == 'PE32' and efi_override:
            shutil.copyfile(efi_override, dst); continue
        src = sorted(glob.glob(os.path.join(src_dir, PAT.get(kind, '*.raw'))))
        if src: shutil.copyfile(src[0], dst)
        elif kind == 'DXE_DEPEX':
            # the M52 module has no depex section (dispatched in APRIORI order): an explicit TRUE depex (TRUE, END), because the
            # INF's "[Depex] TRUE" makes the build expect a .depex file
            open(dst, 'wb').write(b'\x06\x08'); drop.append('DXE_DEPEX->TRUE')
        else:
            drop.append(kind)
            if os.path.exists(dst): os.remove(dst)
    rewrite_inf(inf, guid_new, drop)
    return drop

report = []
# ---- Binaries
for inf in sorted(glob.glob(os.path.join(DEV, 'Binaries', '**', '*.inf'), recursive=True)):
    t = open(inf, errors='ignore').read()
    bn = re.search(r'BASE_NAME\s*=\s*(\S+)', t).group(1); guid = re.search(r'FILE_GUID\s*=\s*(\S+)', t).group(1).upper()
    if bn in MISSING:
        shutil.rmtree(os.path.dirname(inf)); report.append('removed   %s (not in the M52 firmware)' % bn); continue
    g, d = m52_module(bn, guid)
    if not d:
        sys.exit('no M52 module for %s %s' % (bn, guid))
    drop = fill(inf, d, g)
    report.append('M52       %-26s %s%s' % (bn, g, ('  (no ' + ','.join(drop) + ')') if drop else ''))

# ---- RawFiles: by name from the M52 firmware
raw = os.path.join(DEV, 'Binaries', 'RawFiles')
for f in sorted(os.listdir(raw)):
    g, d = m52_byname.get(f, (None, None))
    src = sorted(glob.glob(os.path.join(d, '*.raw'))) if d else []
    if not src: sys.exit('no M52 raw file ' + f)
    shutil.copyfile(src[0], os.path.join(raw, f)); report.append('M52 raw   %s' % f)

# ---- PatchedBinaries
pb = os.path.join(DEV, 'PatchedBinaries')
for name, m52name in (('ClockDxe', 'ClockDxe'), ('UFSDxe', 'UFSDxe'), ('FeatureEnablerDxe', 'FeatureEnablerDxe'), ('DisplayDxe', 'DisplayDxe'),
                      ('PmicDxeLa', 'PmicDxe'), ('ButtonsDxe', 'ButtonsDxe'), ('UsbConfigDxe', 'UsbConfigDxe')):
    inf = os.path.join(pb, name + '.inf')
    g, d = m52_byname.get(m52name, (None, None))
    if not d: sys.exit('no M52 module ' + m52name)
    # test10: A52s byte patches where the A52s has them; ClockDxe stays stock (as on the A52s); qrd7325 ports otherwise
    a52 = os.path.join(A52S, (name if name != 'PmicDxeLa' else 'PmicDxe') + '.efi')
    over = a52 if os.path.exists(a52) else (None if name == 'ClockDxe' else os.path.join(PATCHED, name + '.efi'))
    drop = fill(inf, d, g, over if over and os.path.exists(over) else None)
    report.append('patched   %-18s %s' % (name, 'A52s patch' if over == a52 else ('qrd7325 patch' if over and os.path.exists(over) else 'stock M52 module')))

# ---- .inc files: drop the missing charger modules, use the device ClockDxe
for inc in glob.glob(os.path.join(DEV, '*.inc')) + glob.glob(os.path.join(DEV, 'Binaries', '*.inc')):
    lines = open(inc).read().split('\n'); out = []
    for l in lines:
        if any(re.search(r'[/\\]%s\.inf' % m, l) for m in MISSING) and not l.lstrip().startswith('#'):
            out.append('#' + l + '   # M52XQ: not in the M52 firmware (Samsung charger)'); continue
        if 'QcomPkg/PatchedBinaries/ClockDxe.inf' in l and not l.lstrip().startswith('#'):
            out.append(l.replace('QcomPkg/PatchedBinaries/ClockDxe.inf', 'KodiakPkg/Device/$(TARGET_DEVICE)/PatchedBinaries/ClockDxe.inf')
                       + '   # M52XQ: M52 ClockDxe with the ported patch'); continue
        out.append(l)
    open(inc, 'w').write('\n'.join(out))

# ---- test10: QcomWDogDxe with the A52s patch (function at 0x23bc -> mov w0,#0; ret)
wd = os.path.join(A52S, 'QcomWDogDxe.efi')
if os.path.exists(wd):
    shutil.copyfile(wd, os.path.join(DEV, 'Binaries', 'QcomPkg', 'Drivers', 'QcomWDogDxe', 'QcomWDogDxe.efi')); report.append('A52s patch QcomWDogDxe')

# ---- test4: QcomWDogDxe (the M52 module, depex TRUE) on, early in APRIORI right after TzDxeLA (as on the A52s): ABL leaves the APSS
#      watchdog running and without it the TZ log shows SWDogBark on CPU0 and the phone resets after ~20 s
ap = os.path.join(DEV, 'APRIORI.inc'); s = open(ap).read()
tz = '    INF KodiakPkg/Device/$(TARGET_DEVICE)/Binaries/QcomPkg/Drivers/TzDxe/TzDxeLA.inf\n'
s = s.replace(tz, tz + '    INF KodiakPkg/Device/$(TARGET_DEVICE)/Binaries/QcomPkg/Drivers/QcomWDogDxe/QcomWDogDxe.inf   # M52XQ: APSS watchdog\n', 1)
open(ap, 'w').write(s)
dx = os.path.join(DEV, 'DXE.inc'); s = open(dx).read()
s = s.replace('#INF KodiakPkg/Device/$(TARGET_DEVICE)/Binaries/QcomPkg/Drivers/QcomWDogDxe/QcomWDogDxe.inf',
              'INF KodiakPkg/Device/$(TARGET_DEVICE)/Binaries/QcomPkg/Drivers/QcomWDogDxe/QcomWDogDxe.inf   # M52XQ: APSS watchdog', 1)
open(dx, 'w').write(s)

# ---- hand-written files
for rel in ('Library/PlatformMemoryMapLib/PlatformMemoryMapLib.c', 'PcdsFixedAtBuild.dsc.inc',
            'DeviceTreeBlob/Android/android-m52xq.dtb', 'DeviceTreeBlob/Linux/linux-m52xq.dtb',
            'ACPI/DSDT.aml'):   # DSDT of the A52s UEFI (Samsung SM7325 board) instead of the qrd7325 one - for the first Windows boot
    shutil.copyfile(os.path.join(FILES, rel), os.path.join(DEV, rel)); report.append('own file  ' + rel)

open(os.path.join(DEV, 'M52XQ-REPORT.txt'), 'w').write('\n'.join(report) + '\n')
print('\n'.join(report))
