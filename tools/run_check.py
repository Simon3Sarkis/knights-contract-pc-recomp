"""Did a run go well? python tools/run_check.py <run> [<run to compare with>]
Counts the lines of the log that speak of trouble, tells how the script ended, and with a second run lists the kinds of warnings and
errors that only one of the two has (numbers and addresses left out)."""
import collections
import re
import sys

BAD = re.compile(r'Unable to decode MMIO|unhandled|access violation|exception|crash|FATAL|\[critical\]|VK_ERROR|device lost|TIMED OUT|still running', re.I)
kinds = []
for run in sys.argv[1:3]:
    c = collections.Counter(); bad = collections.Counter(); n = 0; ends = []
    for l in open(f'work/runs/{run}.log', encoding='utf-8', errors='replace'):
        n += 1
        m = re.match(r'\[[^\]]+\] \[(\w+)\] (.*)', l)
        t = re.sub(r'\[t\d+\] ', '', m[2]) if m else l.strip()
        k = re.sub(r'0x[0-9A-Fa-f]+|\b[0-9A-F]{6,}\b|\d+', '#', t)[:150]
        if BAD.search(l): bad[k] += 1
        if m and m[1] in ('warning', 'error', 'critical'): c[f'{m[1]}: {k}'] += 1
        if 'input_script:' in l: ends.append(l.strip()[-90:])
    kinds.append(c)
    print(f'{run}: {n} lines, {sum(c.values())} warnings and errors, last script line: {ends[-1] if ends else "none"}')
    for k, v in bad.most_common(12): print(f'   TROUBLE {v:4} x {k}')
if len(kinds) == 2:
    for i, r in enumerate(sys.argv[1:3]):
        for k in sorted(set(kinds[i]) - set(kinds[1 - i])): print(f'only in {r}: {kinds[i][k]:4} x {k}')
