#!/usr/bin/env python3
"""Pop & crackle edit of a MEMS3 klr3p009 / kfhhi125 .mm3 dump. Always build from the STOCK backup.

  make_tune.py <stock.mm3> <new.mm3> --ign DEG --delay SECONDS [--orpc KPA]

  --ign    base ignition (table 109), 20 kPa column, for the rpm sites in 1600..6000; negative = degrees AFTER TDC
  --delay  overrun fuel-cut entry delay (table 135): TDCs = seconds * rpm / 30 at each site.
           Gear 0 row only (neutral / standing still) unless --all-gears is given.
           Whether the ECU uses rows 1-5 when driving in gear is not established (docs/NOTES.md).
  --orpc   overrun pressure control set point (table 35) at 95 kPa ambient and above; stock is 22 kPa,
           which sits between the 20 and 30 kPa ignition columns and dilutes the retard

Refuses to run unless the table layout and the stock values are exactly what MEMS Mapper showed."""
import sys, struct, argparse
ap = argparse.ArgumentParser(); ap.add_argument('src'); ap.add_argument('dst')
ap.add_argument('--ign', type=float, required=True); ap.add_argument('--delay', type=float, required=True)
ap.add_argument('--orpc', type=float)
ap.add_argument('--all-gears', action='store_true')
a = ap.parse_args()
d = bytearray(open(a.src, 'rb').read())
MAP = 0x2C000                                   # map region (0x13C000) inside the .mm3
rd = lambda off: struct.unpack('>H', d[MAP+off:MAP+off+2])[0]
def wr(off, v):
    assert -0x8000 <= v <= 0x7FFF
    d[MAP+off:MAP+off+2] = struct.pack('>h', v)     # signed: ignition may be after TDC (negative)
def mapsum(): return sum(struct.unpack('>8192H', d[MAP:MAP+0x4000])) & 0xFFFF

assert d[MAP+2:MAP+18] == b'kfhhi125klr3p009' and rd(0x12) == 0x5AA5, 'not the expected map'
used = rd(0); NT = 157; DIR = used - 2 - 2*NT; CK = used - 2
assert (used, DIR) == (0x3A7C, 0x3940)
assert mapsum() == 0x004B, 'source map checksum is not valid'     # ECU rule: sum == A5A5 with the 5AA5 marker read as FFFF
before = mapsum()

def table(n):
    t = rd(DIR + 2*n); nx, ny = rd(t), rd(t+2)
    xs = [rd(t+4+2*i) for i in range(nx)]
    ys = [rd(t+4+2*nx+2*i) for i in range(ny)] if ny > 1 else []     # a one-row table stores no Y axis
    return xs, ys, t + 4 + 2*nx + 2*len(ys), nx

changes = []
def put(name, off, v):
    changes.append((name, off, rd(off), v)); wr(off, v)
# table 109: Ignition - Advance - Base Map (X = MAP kPa x100, Y = rpm, Z = deg x10)
xs, ys, data, nx = table(109)
assert xs == [2000,3000,4000,5000,6000,7000,8000,9000,9500,9800]
assert ys == [800,1000,1250,1400,1700,2100,2600,3100,3700,4100,4750,5250,5750,6000,6500]
assert [rd(data + 2*(r*nx)) for r in range(15)] == [250,180,180,190,230,250,250,350,350,350,350,350,350,350,350], 'base ignition 20 kPa column is not stock'
assert -20 <= a.ign <= 35      # ECU limit 'Ignition Timing - Minimum Allowed' is -40; negative = after TDC
for r, rpm in enumerate(ys):
    if 1600 <= rpm <= 6000: put('ign 20kPa %d rpm' % rpm, data + 2*(r*nx), round(a.ign * 10))
# table 135: Fuelling - ORFCO - Entry Delay TDCs (X = rpm, Y = gear, Z = TDCs)
xs, ys, data, nx = table(135)
assert xs == [2000,2500,3000,3500,4000,5000] and ys == [0,1,2,3,4,5]
STOCK135 = [[30]*6, [35,27,25,25,25,25], [35,32,30,30,20,10], [35,35,46,35,20,20], [45,60,60,65,65,65], [45,65,60,65,65,65]]
assert [[rd(data + 2*(g*nx + c)) for c in range(6)] for g in range(6)] == STOCK135, 'entry delay table is not stock'
assert 0 < a.delay <= 10
for g in (range(6) if a.all_gears else [0]):
    for c, rpm in enumerate(xs): put('delay gear%d %d rpm' % (g, rpm), data + 2*(g*nx + c), round(a.delay * rpm / 30))
# table 35: Overrun - Pressure Control - Set Point (X = ambient kPa x100, Z = kPa x100)
if a.orpc is not None:
    xs, ys, data, nx = table(35)
    assert xs == [7000,9000,9500] and ys == [] and [rd(data + 2*c) for c in range(3)] == [1500,2000,2200], 'overrun pressure set point is not stock'
    assert 15 <= a.orpc <= 22
    put('overrun set point @95kPa', data + 4, round(a.orpc * 100))
# checksum word: keep the 16-bit sum of the map region unchanged
old_ck = rd(CK); new_ck = (old_ck - (mapsum() - before)) & 0xFFFF
d[MAP+CK:MAP+CK+2] = struct.pack('>H', new_ck)
assert mapsum() == 0x004B
open(a.dst, 'xb').write(d)
for name, off, x, y in changes: print('%-26s map+%04x  %5d -> %5d' % (name, off, x, y))
print('checksum word map+%04x  %04x -> %04x; map sum %04x' % (CK, old_ck, new_ck, mapsum()))
