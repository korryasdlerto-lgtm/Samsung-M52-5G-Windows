# M52: Samsung ss_plog (0xF0900000, 2 MB, no-map in the stock android tree) must not be ordinary Windows memory.
import sys
p = sys.argv[1]; s = open(p, newline='').read()
old = '{ "RAM Partition",     0xF0900000, 0x00200000, AddMem, SYS_MEM, SYS_MEM_CAP, Conv, WRITE_BACK_XN },'
new = '{ "SS Plog",           0xF0900000, 0x00200000, AddMem, SYS_MEM, SYS_MEM_CAP, Reserv, WRITE_BACK_XN },   /* M52: Samsung ss_plog */'
if s.count(old) != 1: sys.exit('ss_plog row not found exactly once')
open(p, 'w', newline='').write(s.replace(old, new)); print('ss_plog reserved')
