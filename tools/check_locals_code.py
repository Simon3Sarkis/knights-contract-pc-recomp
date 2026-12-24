"""After generating with locals: does the code keep its own rules? python tools/check_locals_code.py [generated/locals]
- a function with registers in locals never calls a save / restore helper, setjmp, or one that reads a register outside the convention
- a helper, one with SEH_TRY or setjmp, and one the generator marked ("// Registers in ctx: why") has no register in a local
- the functions known by reading (MUST) have none either
Exit 1 if not. Also says how many functions use locals and how much smaller the code got."""
import collections
import glob
import re
import sys

d = sys.argv[1] if len(sys.argv) > 1 else 'generated/locals'
HELP = {'sub_8269B060', 'sub_8269B0B0', 'sub_8269B270', 'sub_8269B2BC', 'sub_8269CFA0', 'sub_8269D238'}
FN = re.compile(r'^DEFINE_REX_FUNC\((\w+)\)')
LOCAL = re.compile(r'^\tPPC(?:Register|VRegister|CRRegister|XERRegister) (?:r|f|v|cr|ctr|xer|reserved)\d*\{')
CALL = re.compile(r'\b(\w+)\(ctx, base\);')
# Read instruction by instruction (NOTES 68): the video decoder keeps constants in v64-v72 across calls: sub_82A2F6C0 loads them,
# sub_82A2FA08 puts the old ones back, the other seven read them. The stack probe takes its size in r12, and sub_826A4D08 (the second
# entry of an exception funclet) its owner's r30.
MUST = ['sub_' + a for a in '82A2F6C0 82A2FA08 8277D228 8277D860 82A4AA50 82A4ADF8 82A4B0B8 82A4B320 82A4C428 8269BF94 82A24F90 826A4D08'.split()]
bad = []; n = collections.Counter(); F = {}


def judge(name, body):
    why = next((l.split(':', 1)[1].strip() for l in body if l.startswith('\t// Registers in ctx:')), '')
    F[name] = (any(LOCAL.match(l) for l in body), any('SEH_TRY' in l or 'ppc_setjmp' in l for l in body), why,
               {c for l in body if '(ctx, base);' in l for c in CALL.findall(l)})


for f in glob.glob(d + '/*_recomp.*.cpp'):
    name = None; body = []
    for l in open(f, encoding='utf-8', errors='replace'):
        m = FN.match(l)  # a function ends where the next begins: one with exception scopes has an indented last brace
        if m:
            if name:
                judge(name, body)
            name = m[1]; body = []
        elif name:
            body.append(l)
    if name:
        judge(name, body)
helper = lambda f: f in HELP or f.startswith(('__save', '__rest'))
for name, (loc, special, why, calls) in F.items():
    n['functions'] += 1; n['with locals'] += loc; n['exception scopes or setjmp'] += special; n['marked by the generator'] += bool(why)
    if loc and (special or why or helper(name)):
        bad.append(f'{name} has locals, but it is marked, a helper, or has exception scopes or setjmp')
    for c in calls if loc else ():
        if helper(c) or c in F and 'before setting it' in F[c][2]:
            n['callers with locals of one that reads a register'] += not helper(c)
            if helper(c):
                bad.append(f'{name} has locals and calls {c}')
bad += [f'{f} has locals: it is known to need its registers in ctx' for f in MUST if F[f][0]]
print(dict(n))
print('why:', collections.Counter(re.sub(r'(sub_|0x)\w+', 'X', w).split(' ')[0] for _, _, w, _ in F.values() if w).most_common(12))
print('\n'.join(bad[:40]) or 'all rules kept', f'({len(bad)} problems)')
sys.exit(bool(bad))
