#!/usr/bin/env python3
"""Package a TWRP boot+dtbo switch ZIP; never flash or change partitions."""
import argparse
import hashlib
from pathlib import Path
import re
import struct
import zipfile

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('mode', choices=['windows', 'ubuntu'])
p.add_argument('boot', type=Path)
p.add_argument('dtbo', type=Path)
p.add_argument('output', type=Path)
p.add_argument('--vendor-boot-sha256', default='not-required')
p.add_argument('--known-images', type=Path, required=True)
a = p.parse_args()
if a.output.exists():
    p.error('output already exists')
if a.mode == 'ubuntu' and not re.fullmatch(r'[0-9a-f]{64}', a.vendor_boot_sha256):
    p.error('Ubuntu requires the SHA-256 of its installed vendor_boot partition')
boot, dtbo = a.boot.read_bytes(), a.dtbo.read_bytes()
if not boot.startswith(b'ANDROID!') or not 4096 <= len(boot) <= 100663296:
    p.error('invalid or oversized Android boot image')
if not dtbo.startswith(bytes.fromhex('d7b7ab1e')) or not 32 <= len(dtbo) <= 25165824:
    p.error('invalid or oversized DTBO image')
if not 32 <= struct.unpack_from('>I', dtbo, 4)[0] <= len(dtbo):
    p.error('DTBO table length exceeds image')
files = {
    'mode': (a.mode + '\n').encode(),
    'bootloader': b'M526BRXXS7CYE1\n',
    'vendor_boot.sha256': (a.vendor_boot_sha256 + '\n').encode(),
    'known-images': a.known_images.read_bytes(),
    'boot.img': boot,
    'dtbo.img': dtbo,
}
manifest = ''.join(f'{hashlib.sha256(data).hexdigest()}  {name}\n' for name, data in files.items())
files['payload.sha256'] = manifest.encode()
files['META-INF/com/google/android/update-binary'] = Path(__file__).with_name('update-binary').read_bytes()
files['META-INF/com/google/android/updater-script'] = b'# Installation is handled by update-binary.\n'
text = ('Galaxy M52 SM-M526BR, bootloader M526BRXXS7CYE1.\n'
        'TWRP: Install this ZIP, wait for DONE, then Reboot -> System.\n'
        'Writes ONLY boot and dtbo. No repartitioning or formatting.\n'
        'Both operating systems must already be installed.\n'
        'Before writing, saves current boot/dtbo (any system, e.g. Mobian) to\n'
        '/external_sd/Win11/backups/<ubuntu|windows|other-HASH> if absent.\n'
        'Existing verified backups are kept unchanged.\n'
        'If ZIP payloads are missing, loads a recognized target pair from its backup folder.\n')
if a.mode == 'windows':
    text += ('Windows: release UEFI v3 (2026-12-02): GpioButtons (Vol+ Front Page, Vol- Qualcomm menu,\n'
             'both = UFP), power/volume navigation, ACPI touch TSC1 = SYNA3908 at I2C 0x4B (for the m52tcm driver).\n')
else:
    text += ('Linux: exact boot/dtbo partition backups from this phone (Mobian / Ubuntu Touch), including IPA firmware.\n'
             'The existing Linux vendor_boot must match the recorded SHA-256.\n')
files['README.txt'] = text.encode()
a.output.parent.mkdir(parents=True, exist_ok=True)
with zipfile.ZipFile(a.output, 'x', compression=zipfile.ZIP_DEFLATED, compresslevel=9, allowZip64=False) as z:
    for name, data in files.items():
        info = zipfile.ZipInfo(name, date_time=(2026, 11, 26, 0, 0, 0))
        info.compress_type = zipfile.ZIP_DEFLATED
        info.external_attr = (0o100755 if name.endswith('update-binary') else 0o100644) << 16
        z.writestr(info, data, compresslevel=9)
with zipfile.ZipFile(a.output) as z:
    if z.testzip() is not None:
        raise SystemExit('ZIP CRC validation failed')
digest = hashlib.sha256(a.output.read_bytes()).hexdigest()
a.output.with_name(a.output.name + '.sha256').write_text(f'{digest}  {a.output.name}\n')
print(f'{a.output}: {a.output.stat().st_size} bytes\n{digest}')
