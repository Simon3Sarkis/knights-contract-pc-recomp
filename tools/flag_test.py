"""Does one compiler flag make the game's code slow? Compiles three generated files with registers in ctx and in locals, each with and without
a flag, and counts what the machine code does. No game, about a minute on 6 processors.

tools/build.sh is for whole builds; this one:  python "F:/Xbox 360 Recomps/_shared/build_turn.py" --label kc_flags -- python "<here>/tools/flag_test.py"
The question (2026-12-23): -fasync-exceptions is on for every generated file on Windows, though only those with exception scopes need it."""
import collections
import concurrent.futures
import os
import re
import subprocess
import time

os.chdir(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
FLAG = '-fasync-exceptions'
FUNCS = ['sub_829AA730', 'sub_822E94C8', 'sub_8225D120', 'sub_827DE480', 'sub_822E3CB8']
NINJA = r'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe'
BUILD = r'out\build\win-amd64-relwithdebinfo'
OUT = r'work\flagtest'
os.makedirs(OUT, exist_ok=True)


def file_of(side, fn):
    d = f'generated/{side}'
    for f in os.listdir(d):
        if '_recomp.' in f and f.endswith('.cpp') and f'\nDEFINE_REX_FUNC({fn})' in open(f'{d}/{f}', encoding='utf-8', errors='replace').read():
            return f


jobs = {}
for side, target in (('default', 'knightscontract_recomp'), ('locals', 'knightscontract_locals_recomp')):
    for fn in FUNCS:
        f = file_of(side, fn)
        obj = f'CMakeFiles/{target}.dir/generated/{side}/{f}.obj'
        cmd = subprocess.run([NINJA, '-C', BUILD, '-t', 'commands', obj], capture_output=True, text=True).stdout.strip().split('\n')[-1]
        # Without the precompiled header: that one is made with the flag, and clang refuses to mix.
        cmd = re.sub(r'-Xclang -include-pch -Xclang (".*?"|\S+)', '', cmd)
        cmd = re.sub(r'-Xclang -include -Xclang (".*?"|\S+)', '', cmd)
        cmd = re.sub(r' -M[DTFQ]*( (".*?"|[^- ]\S*))?(?= )', '', cmd)
        head = os.path.abspath(f'generated/{side}/knightscontract_pch.h')
        for flag in (True, False):
            o = os.path.abspath(f'{OUT}/{side}_{f}_{"with" if flag else "without"}.obj')
            c = re.sub(r' -o (".*?"|\S+)', lambda m: f' -include "{head}" -o "{o}"', cmd)
            if not flag:
                c = c.replace(FLAG, '')
            jobs[(side, f, flag)] = (c, o)


def run(job):
    c, o = job
    t = time.time()
    r = subprocess.run(c, cwd=BUILD, capture_output=True, text=True)
    return r.returncode, r.stderr[-600:], time.time() - t


with concurrent.futures.ThreadPoolExecutor(6) as pool:
    done = dict(zip(jobs, pool.map(run, jobs.values())))
for k, (rc, err, t) in done.items():
    if rc:
        print(k, 'FAILED', err)

table = collections.defaultdict(dict)
for (side, f, flag), (c, o) in jobs.items():
    if done[(side, f, flag)][0]:
        continue
    text = subprocess.run([r'C:\Program Files\LLVM\bin\llvm-objdump.exe', '-d', '--no-show-raw-insn', o], capture_output=True, text=True).stdout
    col = f'{"ctx" if side == "default" else "locals"} {"with" if flag else "without"}'
    total = collections.Counter()
    for m in re.finditer(r'^[0-9a-f]+ <([^>]+)>:\n(.*?)(?=^\S|\Z)', text, re.M | re.S):
        lines = [l.split(':', 1)[1].strip() for l in m[2].split('\n') if ':' in l]
        n = len(lines); mem = sum('(' in l and not l.startswith(('lea', 'nop')) for l in lines)
        total['instructions'] += n; total['memory'] += mem
        name = m[1].replace('__imp__', '')
        if name in FUNCS and n > 20:
            table[name][col] = (n, mem)
    table[f'whole files'][col] = tuple(a + b for a, b in zip(table['whole files'].get(col, (0, 0)), (total['instructions'], total['memory'])))
cols = ['ctx with', 'ctx without', 'locals with', 'locals without']
print(f'{"instructions / memory accesses":32}' + ''.join(f'{c + " " + "flag":>24}' for c in cols))
for name, row in table.items():
    print(f'{name:32}' + ''.join(f'{"%d / %d" % row[c] if c in row else "-":>24}' for c in cols))
