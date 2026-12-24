"""Do two generated folders hold the same functions, wherever they lie? python tools/same_code.py generated/default generated/plain"""
import glob
import hashlib
import sys


def load(d):
    out = {}
    for f in glob.glob(d + '/*_recomp.*.cpp'):
        name = None
        for l in open(f, encoding='utf-8', errors='replace'):
            if l.startswith('DEFINE_REX_FUNC('):
                name = l[16:l.index(')')]; assert name not in out, name
                out[name] = hashlib.md5()
            if name and l.strip():
                out[name].update(l.encode())
    return {n: h.digest() for n, h in out.items()}


a, b = load(sys.argv[1]), load(sys.argv[2])
only_a, only_b = sorted(a.keys() - b.keys()), sorted(b.keys() - a.keys())
diff = sorted(n for n in a.keys() & b.keys() if a[n] != b[n])
print(len(a), 'and', len(b), 'functions; only in the first:', len(only_a), only_a[:5], '; only in the second:', len(only_b), only_b[:5], '; different:', len(diff), diff[:10])
sys.exit(bool(only_a or only_b or diff))
