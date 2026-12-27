# QcDeviceMFT7280.dll (md5 f1d782e4...): IPENode::SetConfigIOData helper 0x1804edba8 copies ImageFormat.lossy (+228) into the
# firmware port ImageInfo.ubwcLossyMode (+0x20) at 0x1804edbe8 "str w8,[x19,#32]" (file +0x4ECFE8). Titan 17x (M52, chipId 488)
# shows tile garbage in the preview with lossy TF reference ports 4/10. Patch: "str wzr,[x19,#32]" = always lossless for firmware.
import hashlib, struct, sys
src, dst = sys.argv[1], sys.argv[2]
d = bytearray(open(src, 'rb').read())
assert hashlib.md5(d).hexdigest().startswith('f1d782e4'), 'not the expected DLL'
o = 0x4ECFE8
assert struct.unpack_from('<I', d, o)[0] == 0xB9002268, 'unexpected instruction'
struct.pack_into('<I', d, o, 0xB900227F)
open(dst, 'wb').write(d)
print('patched', hashlib.sha256(d).hexdigest())
