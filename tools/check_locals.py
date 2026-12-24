"""Is it safe to keep guest registers in C++ locals (codegen options *_as_local)? Reads code generated WITHOUT them.

Usage: python -I tools/check_locals.py [--toml FILE] [generated dir]      about a minute, 4 processes at low priority
--toml writes the list for the generator (registers_in_ctx): every function named under livein, aftercall and handed_back, what
they call or get called by, and the callers. A register a function only passes on counts as read by it too.
With the options a register no longer passes between functions through ctx, so this lists every function that relies on it:
  livein   reads r0/r2/r11/r12, r14-r31, f0, f14-f31, v14-v31, v32-v127, cr, ctr, xer before setting it (saving a register the
           ABI keeps to the own stack does not count): it expects it from its caller
  aftercall  reads a register the ABI gives up over a call (r0, r11, r12, f0, v32-v63, cr0/1/5/6/7, ctr, xer) after a call without setting it
  maybe_unset  its own (saved) register, but read before it is set on some path: harmless unless handed_back names a callee
  switches  stores or loads six or more kept registers somewhere else than on its stack: thread, fiber or exception code
  nosave   changes a register the ABI keeps without saving it first: its caller would see the change through ctx
The __save* / __rest* helpers are left out (the option drops the calls to them).
"""
import collections
import glob
import multiprocessing
import re
import sys

D = 'generated/default'
REG = re.compile(r'\bctx\.(r\d+|f\d+|v\d+|cr\d|ctr|xer|reserved)\b')
FN = re.compile(r'^DEFINE_REX_FUNC\((\w+)\)')
CALL = re.compile(r'\b(\w+)\(ctx, base\);|REX_CALL_INDIRECT_FUNC\(')
GOTO = re.compile(r'\bgoto (loc_\w+);')
ASSIGN = re.compile(r'^(?:--)?ctx\.(r\d+|f\d+|v\d+|cr\d|ctr|xer|reserved)((?:\.\w+)?(?:\[[^\]]*\])?)\s*(=|\.compare|;)(?!=)')
CRSET = re.compile(r'^ctx\.(cr\d)\.(compare|set\w*)')
VSTORE = re.compile(r'^(?:simde)?_?\w*store\w*\((?:\([^)]*\))?\s*&?ctx\.(v\d+)\b')
SAVE = re.compile(r'REX_STORE_U64\((?:ctx\.r1\.u32|ctx\.r12\.u32|ea|ctx\.r11\.u32)[^,]*, ctx\.([rf]\d+)\.u64\)')

# load: 1 = register, 2 = base; store: 3 = base, 4 = register
AWAY = re.compile(r'^ctx\.([rf]\d+)\.u64 = REX_LOAD_U64\(ctx\.(r\d+)\.u32|^REX_STORE_U64\(ctx\.(r\d+)\.u32[^,]*, ctx\.([rf]\d+)\.u64\)')


def kept(r):
    n = int(r[1:]) if r[1:].isdigit() else -1
    return (r[0] in 'rf' and n >= 14) or (r[0] == 'v' and (14 <= n <= 31 or n >= 64)) or r in ('cr2', 'cr3', 'cr4')


def given_up(r):
    n = int(r[1:]) if r[1:].isdigit() else -1
    return r in ('r0', 'r11', 'r12', 'f0', 'cr0', 'cr1', 'cr5', 'cr6', 'cr7', 'ctr', 'xer') or (r[0] == 'v' and 32 <= n <= 63)


def tracked(r):
    return kept(r) or given_up(r) or r in ('r2',)


def analyse(name, L, takes=None):
    takes = takes or {}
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
            regs |= takes.get(c[1], frozenset())  # what the callee expects from here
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
    # Switching code (threads, fibers, exceptions): six or more kept registers stored to or loaded from another place than the stack.
    away = {m[1] or m[4] for l in L for m in [AWAY.search(l)] if m and (m[2] or m[3]) not in ('r1', 'r12') and kept(m[1] or m[4])}
    if len(away) >= 6:
        res['switches'] = sorted(away)
    res['calls'] = {c for c in call if c}
    return res


# Helpers the generated code knows by address only (a scanned entry without a name hides the name): first address of each kind.
HELP = {'sub_8269B060': '__savegprlr_14', 'sub_8269B0B0': '__restgprlr_14', 'sub_8269B270': '__savefpr_14', 'sub_8269B2BC': '__restfpr_14',
        'sub_8269CFA0': '__savevmx_14', 'sub_8269D238': '__restvmx_14'}


def done(name, body):
    return name, (None if name.startswith(('__save', '__rest')) or name in HELP else body)


def functions(path):
    name = None; body = []
    for l in open(path, encoding='utf-8', errors='replace'):
        m = FN.match(l)
        if m:  # a function ends where the next begins: one with exception scopes has an indented last brace
            if name:
                yield done(name, body)
            name = m[1]; body = []; continue
        if name and l.strip() and not l.startswith('}'):
            t = l.strip()
            if not t.startswith('//'):
                body.append(t)
    if name:
        yield done(name, body)


def one_file(path):
    out = []
    for name, body in functions(path):
        if body is None:
            out.append((name, 0, {}, ())); continue
        r = analyse(name, body); calls = r.pop('calls')
        out.append((name, len(body), r, tuple(calls)))
    return path, out


def again(args):
    path, names, takes = args
    out = []
    for name, body in functions(path):
        if name in names:
            r = analyse(name, body, takes); calls = r.pop('calls')
            out.append((name, len(body), r, tuple(calls)))
    return path, out


# Found by reading (NOTES 68): they give a register to a function they reach through a pointer, or load all of them from memory.
BY_HAND = {'sub_82A24F90': 'gives r12 to a pointer call', 'sub_8269B104': 'gives r12 to a pointer call',
           'sub_82A24FEC': 'loads every register from memory'}
HARMLESS = ({'cr0'}, {'cr0', 'cr1', 'cr5', 'cr7'})  # mfcr storing condition registers that nobody set


def main():
    a = sys.argv[1:]; toml = ''
    if a[:1] == ['--toml']:
        toml = a[1]; a = a[2:]
    d = a[0] if a else D
    files = sorted(glob.glob(d + '/*_recomp.*.cpp'))
    where = {}; res = {}
    with multiprocessing.Pool(4, initializer=low) as pool:
        for path, out in pool.imap_unordered(one_file, files):
            for name, n, r, calls in out:
                where[name] = path; res[name] = (n, r, calls)
        callers = collections.defaultdict(set)
        for name, (n, r, calls) in res.items():
            for c in calls:
                callers[c].add(name)
        # a register that a function only passes on to one it calls
        takes = {n: frozenset(v[1]['livein']) for n, v in res.items() if 'livein' in v[1] and set(v[1]['livein']) not in HARMLESS}
        todo = set().union(*[callers[n] for n in takes]) if takes else set()
        rounds = 0
        while todo and rounds < 12:
            rounds += 1; by = collections.defaultdict(set)
            for n in todo:
                by[where[n]].add(n)
            todo = set()
            for path, out in pool.imap_unordered(again, [(p, n, {c: takes[c] for m in n for c in res[m][2] if c in takes}) for p, n in by.items()]):
                for name, n, r, calls in out:
                    res[name] = (n, r, calls); new = frozenset(r.get('livein', ()))
                    if set(new) not in HARMLESS and new and new != takes.get(name):
                        takes[name] = new; todo |= callers[name]
    kinds = collections.Counter(k for n, r, c in res.values() for k in r)
    print(len(res), 'functions;', dict(kinds), f'; {rounds} rounds for registers passed on')
    nosave = {n: set(v[1]['nosave']) for n, v in res.items() if 'nosave' in v[1]}
    need = {}

    def add(name, why):
        if name in res and not name.startswith(('__save', '__rest')) and name not in HELP:
            need.setdefault(name, why)
    for name, (n, r, calls) in res.items():
        back = {c: sorted(nosave[c] & set(r.get('maybe_unset', []) + r.get('livein', []))) for c in calls if c in nosave}
        back = {c: v for c, v in back.items() if v}
        if back:
            r['handed_back'] = back
            add(name, 'gets back ' + ' '.join(sorted(set().union(*back.values()))))
            for c, v in back.items():
                add(c, 'hands back ' + ' '.join(v))
        for c, regs in r.get('aftercall', {}).items():
            if set(regs) not in HARMLESS and c != '?':
                add(name, f"reads {' '.join(regs)} after {c}"); add(c, f"leaves {' '.join(regs)} for {name}")
    for name, (n, r, calls) in res.items():
        if 'switches' in r:
            add(name, 'switches ' + ' '.join(r['switches'])[:60])
            for c in callers[name]:
                add(c, f'calls {name}')
    for name, why in BY_HAND.items():
        add(name, why)
        for c in callers[name]:
            add(c, f'calls {name}')
    for name, regs in takes.items():
        add(name, 'reads ' + ' '.join(sorted(regs)))
        for c in callers[name]:
            add(c, f'calls {name}')
    # A function on the list that changes a kept register without saving it does that in ctx. Its callers then have to save and
    # restore theirs in ctx as well, so that nobody further up sees the change.
    for name in [n for n in need if n in nosave and nosave[n] != {'r31'}]:
        for c in callers[name]:
            add(c, f'calls {name}, which changes kept registers')
    for name, (n, r, calls) in sorted(res.items(), key=lambda x: ('livein' not in x[1][1], 'aftercall' not in x[1][1], str(x[1][1]))):
        if r:
            print(name, n, r)
    print(len(need), 'functions have to keep their registers in ctx')
    if toml:
        with open(toml, 'w', newline='\n') as f:
            f.write('# Functions that read or hand back a register outside the calling convention, and their callers: they keep their registers in\n'
                    '# ctx when the generator puts registers into C++ locals. Made by tools/check_locals.py --toml; don\'t edit.\n'
                    'registers_in_ctx = [\n')
            for name in sorted(need, key=lambda n: n[-8:]):
                m = re.search(r'([0-9A-F]{8})$', name)
                if m:
                    f.write(f'  0x{m[1]},  # {need[name][:100]}\n')
                else:
                    print('NO ADDRESS:', name, need[name])
            f.write(']\n')


def low():
    if sys.platform == 'win32':
        import ctypes
        k = ctypes.windll.kernel32
        k.GetCurrentProcess.restype = ctypes.c_void_p
        k.SetPriorityClass(ctypes.c_void_p(k.GetCurrentProcess()), 0x40)


if __name__ == '__main__':
    low()
    main()
