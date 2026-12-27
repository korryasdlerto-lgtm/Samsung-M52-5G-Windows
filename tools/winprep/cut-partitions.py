# M52 Windows port: read the GPT of the QEMU target disk (4096-byte sectors) and copy the ESP and the Windows (basic data)
# partition into esp.img and win.img, keeping holes (sparse output, only written blocks take space).
import struct, sys, uuid
disk, out = sys.argv[1], sys.argv[2]
SS = 4096
ESP = uuid.UUID('C12A7328-F81F-11D2-BA4B-00A0C93EC93B')
BASIC = uuid.UUID('EBD0A0A2-B9E5-4433-87C0-68B6B72699C7')
f = open(disk, 'rb')
f.seek(SS); h = f.read(92)
assert h[:8] == b'EFI PART', 'no GPT with 4096-byte sectors'
ent_lba, n, esize = struct.unpack_from('<QII', h, 72)
f.seek(ent_lba * SS); ents = f.read(n * esize)
parts = []
for i in range(n):
    e = ents[i * esize:(i + 1) * esize]
    t = uuid.UUID(bytes_le=e[:16])
    if t.int == 0: continue
    first, last = struct.unpack_from('<QQ', e, 32)
    name = e[56:128].decode('utf-16-le').rstrip('\0')
    parts.append((t, first, last, name))
    print('part %d %s %s lba %d-%d (%d MiB)' % (i + 1, t, name, first, last, (last - first + 1) * SS >> 20))

def cut(first, last, path):
    o = open(path, 'wb'); f.seek(first * SS); left = (last - first + 1) * SS; zero = bytes(1 << 20)
    while left:
        b = f.read(min(left, 1 << 20)); left -= len(b)
        if b == zero[:len(b)]: o.seek(len(b), 1)
        else: o.write(b)
    o.truncate(); o.close()
    print(path, (last - first + 1) * SS)

for t, first, last, name in parts:
    if t == ESP: cut(first, last, out + '/esp.img')
    elif t == BASIC: cut(first, last, out + '/win.img')
