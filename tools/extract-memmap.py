# M52 Windows port: pull the platform memory map (ARM_MEMORY_REGION_DESCRIPTOR_EX array) out of a built UEFI module (PrePi/SEC TE or PE)
import struct, sys
d = open(sys.argv[1], 'rb').read()
i = d.find(b'HYP\0')
while i >= 0 and struct.unpack_from('<Q', d, i + 32)[0] != 0x80000000:
    i = d.find(b'HYP\0', i + 1)
if i < 0: sys.exit('no map')
# stride = distance to the next record ("BOOT" or any printable name whose address follows)
for stride in (56, 64, 72, 80):
    n = d[i + stride:i + stride + 32].split(b'\0')[0]
    if n and all(32 <= c < 127 for c in n) and struct.unpack_from('<Q', d, i + stride + 32)[0] >= 0x80000000:
        break
print('# stride', stride)
o = i
while True:
    name = d[o:o + 32].split(b'\0')[0]
    if not name or name == b'Terminator': break
    addr, length = struct.unpack_from('<QQ', d, o + 32)
    rest = struct.unpack_from('<%dI' % ((stride - 48) // 4), d, o + 48)
    print('%-20s 0x%09x 0x%09x end 0x%09x  %s' % (name.decode(), addr, length, addr + length, ' '.join('%x' % r for r in rest)))
    o += stride
