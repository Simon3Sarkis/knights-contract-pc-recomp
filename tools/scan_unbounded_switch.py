"""List computed jumps (table load -> mtctr -> bctr) with no bounds check (cmplwi + bgt/ble) shortly
before them. FIFA Street 3 lesson: the analyzer over-reads such tables and pulls the next function in;
each hit needs a look and, if real, a [[switch_tables]] entry sized by what the callers enforce.
scan_unbounded_switch.py <bin> [lo hi]"""
import struct, sys
d = open(sys.argv[1], 'rb').read(); B = 0x82000000
lo = int(sys.argv[2], 16) if len(sys.argv) > 2 else 0x82160000
hi = int(sys.argv[3], 16) if len(sys.argv) > 3 else 0x82BB0870
def w(a): return struct.unpack_from('>I', d, a - B)[0]
for pc in range(lo, hi, 4):
    if w(pc) != 0x4E800420:  # bctr
        continue
    window = [w(pc - 4 * i) for i in range(1, 14)]
    loads = [x for x in window[:8] if x >> 26 == 31 and ((x >> 1) & 0x3FF) in (87, 279, 23)]  # lbzx lhzx lwzx
    if not loads or not any(x & 0xFC1FFFFF == 0x7C0903A6 for x in window[:3]):
        continue
    bounded = False
    for x in window + [w(pc - 4 * i) for i in range(14, 24)]:
        if x >> 26 == 10:  # cmpli
            bounded = True
    if not bounded:
        print(f"{pc:08X} computed jump with no cmplwi in the 23 instructions before it")
