"""List the shaders in an SDK shader storage file (.xsh) and look for each one's microcode in files.

Usage: python tools/xsh_find.py <file.xsh> <file or dir> [...]
For every stored shader (XXH3 hash, type, size) prints where its microcode occurs byte for byte
(big-endian, as stored), or "-" if nowhere. Reads only.
"""
import os, struct, sys, collections

def read_xsh(path):
    d = open(path, 'rb').read()
    pos = 8  # magic + version
    out = []
    while pos + 12 <= len(d):
        h, w = struct.unpack_from('<QI', d, pos)
        n = w & 0x7FFFFFFF; t = 'pixel' if w >> 31 else 'vertex'
        u = d[pos + 12: pos + 12 + n * 4]
        if len(u) < n * 4: break
        out.append((h, t, n, u)); pos += 12 + n * 4
    return out

def files(args):
    for a in args:
        if os.path.isdir(a):
            for dp, dn, fn in os.walk(a):
                for f in fn: yield os.path.join(dp, f)
        else:
            yield a

if __name__ == '__main__':
    sh = read_xsh(sys.argv[1])
    uniq = {s[0]: s for s in sh}
    print(f'{len(sh)} records, {len(uniq)} distinct shaders '
          f'({sum(1 for s in uniq.values() if s[1]=="pixel")} pixel, {sum(1 for s in uniq.values() if s[1]=="vertex")} vertex)')
    found = collections.defaultdict(list)
    for p in files(sys.argv[2:]):
        d = open(p, 'rb').read()
        for h, t, n, u in uniq.values():
            i = d.find(u)
            if i >= 0: found[h].append(f'{os.path.basename(p)}+0x{i:X}')
    hit = {'pixel': 0, 'vertex': 0}
    for h, t, n, u in uniq.values():
        if found[h]: hit[t] += 1
        if '-v' in sys.argv: print(f'{h:016X} {t:6s} {n:5d}  {" ".join(found[h][:3]) or "-"}')
    print('found byte for byte:', hit)
