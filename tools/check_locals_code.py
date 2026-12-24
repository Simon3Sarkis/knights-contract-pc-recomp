"""After generating with locals: does the code keep its own rules? python tools/check_locals_code.py [generated/locals] [list.toml]
- a function with registers in locals never calls a save / restore helper, setjmp, or a function that takes or gives a register outside the convention
- a function on the list, a helper, one with SEH_TRY or setjmp has no register in a local
Exit 1 if not. Also says how many functions use locals and how much smaller the code got."""
import collections
import glob
import re
import sys

d = sys.argv[1] if len(sys.argv) > 1 else 'generated/locals'
toml = sys.argv[2] if len(sys.argv) > 2 else 'config/knightscontract_locals.toml'
listed = {'sub_' + a: why for a, why in re.findall(r'^\s*0x([0-9A-F]{8}),  # (.*)$', open(toml).read(), re.M)}
# Those that take a register; the others may be called from anywhere.
odd = {f for f, why in listed.items() if why.startswith('reads') and ' after ' not in why}
HELP = {'sub_8269B060', 'sub_8269B0B0', 'sub_8269B270', 'sub_8269B2BC', 'sub_8269CFA0', 'sub_8269D238'}
FN = re.compile(r'^DEFINE_REX_FUNC\((\w+)\)')
LOCAL = re.compile(r'^\tPPC(?:Register|VRegister|CRRegister|XERRegister) (?:r|f|v|cr|ctr|xer|reserved)\d*\{')
CALL = re.compile(r'\b(\w+)\(ctx, base\);')
# Read instruction by instruction (NOTES 68): the video decoder keeps constants in v64-v72 across calls: sub_82A2F6C0 loads them,
# sub_82A2FA08 puts the old ones back, the other seven read them. And the stack probe, which takes its size in r12.
MUST = ['sub_' + a for a in '82A2F6C0 82A2FA08 8277D228 8277D860 82A4AA50 82A4ADF8 82A4B0B8 82A4B320 82A4C428 8269BF94 82A24F90'.split()]
bad = [f'{f} is not on the list' for f in MUST if f not in listed]; n = collections.Counter(); seen = set()


def judge(name, body):
    loc = any(LOCAL.match(l) for l in body); special = any('SEH_TRY' in l or 'ppc_setjmp' in l for l in body)
    n['functions'] += 1; n['with locals'] += loc; n['exception scopes or setjmp'] += special
    if name in listed:
        seen.add(name)
    is_help = name.startswith(('__save', '__rest')) or name in HELP
    if loc and (special or is_help or name in listed):
        bad.append(f'{name} has locals but is ' + ('listed' if name in listed else 'a helper, or has exception scopes or setjmp'))
    if loc:
        for c in {c for l in body if '(ctx, base);' in l for c in CALL.findall(l)}:
            if c in HELP or c.startswith(('__save', '__rest')) or c in odd:
                bad.append(f'{name} has locals and calls {c}')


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
print(dict(n), '| on the list:', len(listed), 'of them found', len(seen))
print('\n'.join(bad[:40]) or 'all rules kept', f'({len(bad)} problems)')
sys.exit(bool(bad))
