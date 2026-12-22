"""Is it safe to keep guest registers in C++ locals (codegen options *_as_local)? Reads code generated WITHOUT them.

Usage: python -I tools/check_locals.py [generated dir]
With the options a register no longer passes between functions through ctx, so this lists every function that relies on it:
  livein   reads r0/r2/r11/r12, r14-r31, f0, f14-f31, v14-v31, v32-v127, cr, ctr, xer before setting it (saving a register the
           ABI keeps to the own stack does not count): it expects it from its caller
  aftercall  reads a register the ABI gives up over a call (r0, r11, r12, f0, v32-v63, cr0/1/5/6/7, ctr, xer) after a call without setting it
  maybe_unset  its own (saved) register, but read before it is set on some path: harmless unless handed_back names a callee
  nosave   changes a register the ABI keeps without saving it first: its caller would see the change through ctx
The __save* / __rest* helpers are left out (the option drops the calls to them).
"""
import collections
import glob
import re
import sys

D = sys.argv[1] if len(sys.argv) > 1 else 'generated/default'
REG = re.compile(r'\bctx\.(r\d+|f\d+|v\d+|cr\d|ctr|xer|reserved)\b')
FN = re.compile(r'^DEFINE_REX_FUNC\((\w+)\)')
CALL = re.compile(r'\b(\w+)\(ctx, base\);|REX_CALL_INDIRECT_FUNC\(')
GOTO = re.compile(r'\bgoto (loc_\w+);')
ASSIGN = re.compile(r'^(?:--)?ctx\.(r\d+|f\d+|v\d+|cr\d|ctr|xer|reserved)((?:\.\w+)?(?:\[[^\]]*\])?)\s*(=|\.compare|;)(?!=)')
CRSET = re.compile(r'^ctx\.(cr\d)\.(compare|set\w*)')
VSTORE = re.compile(r'^(?:simde)?_?\w*store\w*\((?:\([^)]*\))?\s*&?ctx\.(v\d+)\b')
SAVE = re.compile(r'REX_STORE_U64\((?:ctx\.r1\.u32|ctx\.r12\.u32|ea|ctx\.r11\.u32)[^,]*, ctx\.([rf]\d+)\.u64\)')


def kept(r):
    n = int(r[1:]) if r[1:].isdigit() else -1
    return (r[0] in 'rf' and n >= 14) or (r[0] == 'v' and (14 <= n <= 31 or n >= 64)) or r in ('cr2', 'cr3', 'cr4')


def given_up(r):
    n = int(r[1:]) if r[1:].isdigit() else -1
    return r in ('r0', 'r11', 'r12', 'f0', 'cr0', 'cr1', 'cr5', 'cr6', 'cr7', 'ctr', 'xer') or (r[0] == 'v' and 32 <= n <= 63)


def tracked(r):
    return kept(r) or given_up(r) or r in ('r2',)


def analyse(name, L):
    n = len(L)
    use = [frozenset()] * n; df = [frozenset()] * n; succ = [()] * n; call = [None] * n
    labels = {l[:-1]: i for i, l in enumerate(L) if l.endswith(':') and l.startswith('loc_')}
    saved = set()
    for i, l in enumerate(L):
        nxt = (i + 1,) if i + 1 < n else ()
        succ[i] = nxt
        if not l or l.endswith(':') and not l.startswith('case') or l == '}':
            continue
        if l.startswith('default:') or l.startswith('case '):
            continue
        # The sticky overflow bit is never set by the generated code; |= crN.xx is mfcr saving the condition registers.
        t = l.replace('ctx.xer.so', '')
        if re.search(r'\|= ctx\.cr\d\.(lt|gt|eq|so) \?', l):
            t = re.sub(r'ctx\.cr\d', '', l)
        regs = {r for r in REG.findall(t) if tracked(r)}
        d = set()
        m = ASSIGN.match(l)
        if m and tracked(m[1]):
            body = l[m.end(1) + 4:]
            whole = not (m[1][0] == 'v' and m[2].count('[')) and not (m[1][:2] == 'cr' and '.compare' not in l[:22])
            if not l.startswith('--'):
                d.add(m[1]) if whole or m[1][0] in 'vc' else None
                if m[1] == 'xer':
                    d.add('xer')
                if not re.search(r'\bctx\.' + m[1] + r'\b', body):
                    regs.discard(m[1])
        m = CRSET.match(l)
        if m:
            d.add(m[1]); regs.discard(m[1]); regs.discard('xer')  # compare only copies the sticky overflow bit
        m = VSTORE.match(l)
        if m:
            d.add(m[1])
            if len(re.findall(r'\bctx\.' + m[1] + r'\b', l)) == 1:
                regs.discard(m[1])
        m = SAVE.search(l)
        if m and kept(m[1]):
            saved.add(m[1]); regs.discard(m[1])
        if 'store' in l and 'VectorMaskL' in l and l.startswith('simde_mm_store') and '(ea)' in l:
            for r in REG.findall(l):
                if kept(r):
                    saved.add(r); regs.discard(r)
        c = CALL.search(l)
        if c:
            call[i] = c[1] or '?'
        if l.startswith('return') or '__builtin_trap()' in l or l.startswith('REX_FATAL'):
            succ[i] = ()
        elif l.startswith('goto '):
            t = labels.get(GOTO.search(l)[1]); succ[i] = (t,) if t is not None else ()
        elif l.startswith('if (') and l.endswith('{'):
            dep = 1; j = i + 1
            while j < n and dep:
                dep += L[j].count('{') - L[j].count('}'); j += 1
            succ[i] = nxt + ((j,) if j < n else ())
        elif l.startswith('if (') and GOTO.search(l):
            t = labels.get(GOTO.search(l)[1]); succ[i] = nxt + ((t,) if t is not None else ())
        elif l.startswith('switch ('):
            out = []; j = i + 1
            while j < n and L[j] != '}':
                if L[j].startswith(('case ', 'default')):
                    out.append(j)
                j += 1
            succ[i] = tuple(out)
        use[i] = frozenset(regs); df[i] = frozenset(d)
    # backwards liveness
    live = [frozenset()] * (n + 1)
    pred = [[] for _ in range(n)]
    for i in range(n):
        for s in succ[i]:
            pred[s].append(i)
    work = collections.deque(range(n - 1, -1, -1)); inq = [True] * n
    after = [frozenset()] * n
    while work:
        i = work.popleft(); inq[i] = False
        o = frozenset().union(*[live[s] for s in succ[i]]) if succ[i] else frozenset()
        after[i] = o
        k = o - df[i]
        if call[i] and not call[i].startswith(('__save', '__rest')) and call[i] not in HELP:
            k = frozenset(r for r in k if not given_up(r))
        v = k | use[i]
        if v != live[i]:
            live[i] = v
            for p in pred[i]:
                if not inq[p]:
                    inq[p] = True; work.append(p)
    defs = set().union(*df) if n else set()
    helpers = {c for c in call if c and (c.startswith('__save') or c in HELP)}
    res = {}
    ac = {}
    for i in range(n):
        if call[i] and not call[i].startswith(('__save', '__rest')) and call[i] not in HELP and not call[i].startswith('__imp__'):
            bad = [r for r in after[i] if given_up(r)]
            if bad:
                ac[call[i]] = sorted(set(ac.get(call[i], [])) | set(bad))
    if ac:
        res['aftercall'] = ac
    ns = set()
    for r in defs:
        if not kept(r) or r in saved:
            continue
        k, num = r[0], int(r[1:]) if r[1:].isdigit() else -1
        ok = False
        for h in helpers:
            m = re.match(r'__save(gprlr|fpr|vmx)_(\d+)', HELP.get(h, h))
            if m and {'gprlr': 'r', 'fpr': 'f', 'vmx': 'v'}[m[1]] == k and num >= int(m[2]):
                ok = True
        if not ok:
            ns.add(r)
    own = {q for q in live[0] if kept(q) and q in defs and q not in ns}
    if own:  # saved by this function, so its own; read before set on some path only (left over from the caller, or never taken)
        res['maybe_unset'] = sorted(own)
    if n and live[0] - own:
        res['livein'] = sorted(live[0] - own)
    if ns:
        res['nosave'] = sorted(ns)
    res['calls'] = {c for c in call if c}
    return res


# Helpers the generated code knows by address only (a scanned entry without a name hides the name): first address of each kind.
HELP = {'sub_8269B060': '__savegprlr_14', 'sub_8269B0B0': '__restgprlr_14', 'sub_8269B270': '__savefpr_14', 'sub_8269B2BC': '__restfpr_14',
        'sub_8269CFA0': '__savevmx_14', 'sub_8269D238': '__restvmx_14'}
if __name__ == '__main__':
    total = 0; kinds = collections.Counter(); out = []
    for f in sorted(glob.glob(D + '/*_recomp.*.cpp')):
        name = None; body = []
        for l in open(f, encoding='utf-8', errors='replace'):
            m = FN.match(l)
            if m:
                name = m[1]; body = []; continue
            if name and l.startswith('}'):
                total += 1
                if not name.startswith(('__save', '__rest')) and name not in HELP:
                    r = analyse(name, body)
                    calls = r.pop('calls')
                    if r:
                        out.append((name, len(body), r, calls))
                        for k in r:
                            kinds[k] += 1
                name = None; continue
            if name:
                s = l.strip()
                if s and not s.startswith('//'):
                    body.append(s)
    print(total, 'functions;', dict(kinds))
    nosave = {name: set(r['nosave']) for name, _, r, _ in out if 'nosave' in r}
    for name, n, r, calls in sorted(out, key=lambda x: ('livein' not in x[2], 'aftercall' not in x[2], str(x[2]))):
        # a callee that changes a register this function reads without setting it: a value handed back
        back = {c: sorted(nosave[c] & set(r.get('maybe_unset', []) + r.get('livein', []))) for c in calls if c in nosave}
        back = {c: v for c, v in back.items() if v}
        if back:
            r['handed_back'] = back
        print(name, n, r)
