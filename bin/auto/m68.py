"""m68.py <full dump.mm3> <hex address>[:count] ...
Disassemble MEMS3 (CPU32) firmware out of a full .mm3 read. Needs capstone (pip install capstone).
As a module: set MEMS_DUMP to the dump first, then m68.dis(0x12D3CA, 40); m68.f is the firmware, m68.m the map."""
import os, sys
from capstone import Cs, CS_ARCH_M68K, CS_MODE_BIG_ENDIAN, CS_MODE_M68K_020

BASE = 0x110000     # firmware sits at file offset 0 of a .mm3; the map (0x13C000) follows at 0x2C000
md = Cs(CS_ARCH_M68K, CS_MODE_BIG_ENDIAN | CS_MODE_M68K_020)
f = m = b''

def load(path):
    global f, m
    d = open(path, 'rb').read(); f = d[:0x2C000]; m = d[0x2C000:0x30000]

def dis(addr, n=40):
    off = addr - BASE; out = []
    for ins in md.disasm(f[off:off + n * 10], addr):
        out.append('%06x: %-10s %s' % (ins.address, ins.mnemonic, ins.op_str))
        if len(out) >= n: break
    return '\n'.join(out)

if os.environ.get('MEMS_DUMP'): load(os.environ['MEMS_DUMP'])
if __name__ == '__main__':
    if len(sys.argv) < 3: sys.exit(__doc__)
    load(sys.argv[1])
    for a in sys.argv[2:]:
        addr, _, n = a.partition(':'); print(dis(int(addr, 16), int(n or 40))); print('~~~')
