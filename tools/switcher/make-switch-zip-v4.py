#!/usr/bin/env python3
"""Package a universal M52 TWRP switch ZIP (v4, with banner and progress bar); never flashes or changes partitions.

windows: carries boot (UEFI) + Windows dtbo. When run from any Linux, the switch saves that Linux
         boot/dtbo + vendor_boot hash on the microSD and records it as the last Linux.
linux:   carries no images; restores the last saved Linux (Mobian, Ubuntu Touch, Sailfish, pmOS, ...).
"""
import argparse
import hashlib
from pathlib import Path
import struct
import zipfile

WINDOWS_DTBO = 'fb9dbf321808eb8aaac317fe49cb306af9b0b729f2e2c4d9006752b9e103c7b0'
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('mode', choices=['windows', 'linux'])
p.add_argument('output', type=Path)
p.add_argument('--boot', type=Path, help='UEFI boot image (windows mode)')
p.add_argument('--dtbo', type=Path, help='Windows dtbo image (windows mode)')
p.add_argument('--banner', type=Path, required=True, help='text shown first in TWRP: name vN, contents, author, git')
p.add_argument('--uefi-note', default='', help='one README line describing the UEFI build')
a = p.parse_args()
if a.output.exists():
    p.error('output already exists')
files = {
    'mode': (a.mode + '\n').encode(),
    'bootloader': b'M526BRXXS7CYE1\n',
    'banner': a.banner.read_bytes(),
    'windows-dtbo.sha256': (WINDOWS_DTBO + '\n').encode(),
}
if a.mode == 'windows':
    if not a.boot or not a.dtbo:
        p.error('windows mode needs --boot and --dtbo')
    boot, dtbo = a.boot.read_bytes(), a.dtbo.read_bytes()
    if not boot.startswith(b'ANDROID!') or not 4096 <= len(boot) <= 100663296:
        p.error('invalid or oversized Android boot image')
    if not dtbo.startswith(bytes.fromhex('d7b7ab1e')) or not 32 <= len(dtbo) <= 25165824:
        p.error('invalid or oversized DTBO image')
    if not 32 <= struct.unpack_from('>I', dtbo, 4)[0] <= len(dtbo):
        p.error('DTBO table length exceeds image')
    if hashlib.sha256(dtbo).hexdigest() != WINDOWS_DTBO:
        p.error('dtbo is not the known Windows dtbo')
    files['boot.img'], files['dtbo.img'] = boot, dtbo
elif a.boot or a.dtbo:
    p.error('linux mode carries no images')
manifest = ''.join(f'{hashlib.sha256(data).hexdigest()}  {name}\n' for name, data in files.items())
files['payload.sha256'] = manifest.encode()
files['META-INF/com/google/android/update-binary'] = Path(__file__).with_name('update-binary-v4').read_bytes()
files['META-INF/com/google/android/updater-script'] = b'# Installation is handled by update-binary.\n'
text = ('Galaxy M52 SM-M526BR, bootloader M526BRXXS7CYE1. Universal switcher v4.\n'
        'TWRP: Install this ZIP, wait for DONE, then Reboot -> System.\n'
        'Writes ONLY boot and dtbo. No repartitioning or formatting. vendor_boot is never written.\n'
        'Windows is recognised by its dtbo; any other dtbo counts as Linux (any distribution).\n'
        'Before writing, the installed boot/dtbo are saved to /external_sd/Win11/backups/<windows|linux>-<8 hex>\n'
        'if absent; existing verified backups are kept unchanged.\n')
if a.mode == 'windows':
    text += ('Windows: writes the UEFI and Windows dtbo from this ZIP. When leaving Linux, its backup folder\n'
             '(with the vendor_boot SHA-256) is recorded in /external_sd/Win11/backups/last-linux.\n')
    if a.uefi_note:
        text += 'UEFI: ' + a.uefi_note + '\n'
else:
    text += ('Linux: carries no images. Restores the Linux named in /external_sd/Win11/backups/last-linux\n'
             'after checking its SHA256SUMS and that vendor_boot is unchanged since it was saved.\n'
             'If Linux was reinstalled (vendor_boot differs) or nothing is recorded, it refuses and writes nothing.\n')
files['README.txt'] = text.encode()
a.output.parent.mkdir(parents=True, exist_ok=True)
with zipfile.ZipFile(a.output, 'x', compression=zipfile.ZIP_DEFLATED, compresslevel=9, allowZip64=False) as z:
    for name, data in files.items():
        info = zipfile.ZipInfo(name, date_time=(2026, 12, 27, 0, 0, 0))
        info.compress_type = zipfile.ZIP_DEFLATED
        info.external_attr = (0o100755 if name.endswith('update-binary') else 0o100644) << 16
        z.writestr(info, data, compresslevel=9)
with zipfile.ZipFile(a.output) as z:
    if z.testzip() is not None:
        raise SystemExit('ZIP CRC validation failed')
digest = hashlib.sha256(a.output.read_bytes()).hexdigest()
a.output.with_name(a.output.name + '.sha256').write_text(f'{digest}  {a.output.name}\n')
print(f'{a.output}: {a.output.stat().st_size} bytes\n{digest}')
