"""Find where the generated code builds an address (lis rX,hi ... addi/ori/lwz/stw rY,lo(rX)).

    python tools/xref.py 0x821001F4 [0x820F5C00 ...]

Prints the generated file, line, function and instruction of each use (within 24 lines of its lis).
"""
import glob
import re
import sys

GEN = 'generated/default/knightscontract_recomp.*.cpp'


def main():
    targets = [int(a, 16) for a in sys.argv[1:]]
    wants = {}
    for t in targets:
        hi = (t >> 16) + (1 if t & 0x8000 else 0)
        hi = hi - 0x10000 if hi >= 0x8000 else hi
        lo = t & 0xFFFF
        lo = lo - 0x10000 if lo >= 0x8000 else lo
        wants[t] = (hi, lo)
    for f in sorted(glob.glob(GEN)):
        cur = None
        recent = {}  # reg -> (hi, line number)
        for n, l in enumerate(open(f, encoding='latin-1'), 1):
            m = re.match(r'DEFINE_REX_FUNC\((sub_[0-9A-F]+)\)', l)
            if m:
                cur, recent = m.group(1), {}
                continue
            l = l.strip()
            if not l.startswith('// '):
                continue
            ins = l[3:]
            m = re.match(r'lis (r\d+),(-?\d+)$', ins)
            if m:
                recent[m.group(1)] = (int(m.group(2)), n)
                continue
            m = re.match(r'(addi|ori|lwz|lhz|lbz|lfs|lfd|stw|sth|stb|stfs|ld|std) (r\d+|f\d+),(r\d+),(-?\d+)$', ins) or \
                re.match(r'(lwz|lhz|lbz|lfs|lfd|stw|sth|stb|stfs|ld|std) (r\d+|f\d+),(-?\d+)\((r\d+)\)$', ins)
            if not m:
                continue
            if m.re.pattern.startswith('(addi'):
                base, off = m.group(3), int(m.group(4))
            else:
                base, off = m.group(4), int(m.group(3))
            if base in recent and n - recent[base][1] <= 24:
                for t, (hi, lo) in wants.items():
                    if recent[base][0] == hi and off == lo:
                        print(f'{t:08X} {f.split(".")[-2]}:{n} {cur} {ins}')


if __name__ == '__main__':
    main()
