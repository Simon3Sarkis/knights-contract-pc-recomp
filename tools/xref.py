"""Find the functions that load a guest address (lis + addi/ori/lwz pairs) in the generated code.

    python tools/xref.py 0x820E3254 [0x...]

Reads generated/default/*.cpp (the recompiler keeps each PPC instruction as a comment). Prints the function
and the instruction for each hit. Within a function a register keeps the last lis value it was given.
"""
import glob
import re
import sys

LIS = re.compile(r'^\s*// lis r(\d+),(-?\d+)')
USE = re.compile(r'^\s*// (addi|lwz|lbz|lhz|stw|lfs|lfd|ld|ori) r(\d+),(?:(-?\d+)\(r(\d+)\)|r(\d+),(-?\d+))')
FUNC = re.compile(r'^DEFINE_REX_FUNC\((sub_[0-9A-F]+)\)')


def main():
    targets = {int(a, 16) for a in sys.argv[1:]}
    files = sorted(glob.glob('generated/default/*_recomp.*.cpp'))
    for path in files:
        func, regs = '?', {}
        with open(path, encoding='utf-8', errors='ignore') as f:
            for line in f:
                m = FUNC.match(line)
                if m:
                    func, regs = m.group(1), {}
                    continue
                m = LIS.match(line)
                if m:
                    regs[int(m.group(1))] = (int(m.group(2)) & 0xFFFF) << 16
                    continue
                m = USE.match(line)
                if not m:
                    continue
                if m.group(3) is not None:  # op rD,disp(rA)
                    base, disp = int(m.group(4)), int(m.group(3))
                else:  # op rD,rA,imm
                    base, disp = int(m.group(5)), int(m.group(6))
                if base not in regs:
                    continue
                addr = (regs[base] + (disp if m.group(1) != 'ori' else disp & 0xFFFF)) & 0xFFFFFFFF
                if addr in targets:
                    print(f'{addr:08X} {func} {line.strip()[3:]}')


if __name__ == '__main__':
    main()
