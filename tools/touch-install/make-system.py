#!/usr/bin/env python3
"""make-system.py SYSTEM.in SYSTEM.out - adds service m52tcminst (runs C:\\m52tcm\\install.cmd once at boot).
Works only on local files; changes nothing else in the hive."""
import struct, sys, shutil, hivex
src, dst = sys.argv[1:3]
shutil.copyfile(src, dst)
h = hivex.Hivex(dst, write=True)
root = h.root()
sel = h.node_get_child(root, 'Select')
cur = dict((v and h.value_key(v), h.value_value(v)[1]) for v in h.node_values(sel))
nums = {struct.unpack('<I', cur[k])[0] for k in ('Current', 'Default') if k in cur}
sets = ['ControlSet%03d' % n for n in sorted(nums)]
print('control sets:', sets)
def sz(s): return (s + '\0').encode('utf-16le')
for cs in sets:
    svcs = h.node_get_child(h.node_get_child(root, cs), 'Services')
    assert h.node_get_child(svcs, 'm52tcminst') is None, 'already present'
    n = h.node_add_child(svcs, 'm52tcminst')
    h.node_set_values(n, [
        {'key': 'Type', 't': 4, 'value': struct.pack('<I', 0x10)},
        {'key': 'Start', 't': 4, 'value': struct.pack('<I', 2)},
        {'key': 'ErrorControl', 't': 4, 'value': struct.pack('<I', 0)},
        {'key': 'ImagePath', 't': 2, 'value': sz(r'cmd.exe /c C:\m52tcm\install.cmd')},
        {'key': 'ObjectName', 't': 1, 'value': sz('LocalSystem')},
        {'key': 'DisplayName', 't': 1, 'value': sz('m52tcm one-time installer')},
    ])
h.commit(None)
print('written', dst)
