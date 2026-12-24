"""Watts and clocks per side of a switched run on the Deck (tools/ab_script.py, tools/deck/monitor.sh): ab_watts.py [--names off,on] run ...
A monitor line averages the 4 s or so before it; it counts only if the switch had stood still for that long and 2 s more."""
import collections
import re
import sys

a = sys.argv[1:]
names = ['off', 'on']
if a[:1] == ['--names']:
    names = a[1].split(','); a = a[2:]
sec = lambda h, m, s: int(h) * 3600 + int(m) * 60 + float(s)
for run in a:
    turns = []; end = 1e9
    for l in open(f'work/runs/{run}.log', errors='replace'):
        m = re.match(r'\[\S+ (\d+):(\d+):([\d.]+)\].*input_script:.*: (ab: (\d)|phase: end)', l)
        if m and m[5]:
            turns.append((sec(m[1], m[2], m[3]), int(m[5])))
        elif m:
            end = sec(m[1], m[2], m[3])
    got = collections.defaultdict(list)
    for m in re.finditer(r'^t (\d+):(\d+):([\d.]+) cpu (\d+) MHz gpu (\d+)Mhz busy (\d+)% apu ([\d.]+) W', open(f'work/runs/{run}.mon.txt').read(), re.M):
        t = sec(m[1], m[2], m[3]); last = [x for x in turns if x[0] <= t]
        if last and t <= end and t - last[-1][0] >= 6.5:
            got[last[-1][1]].append((float(m[7]), int(m[4]), int(m[5])))
    for k, v in sorted(got.items()):
        print(f'{run} {names[k]:4} {len(v):3} readings: ' + ', '.join(f'{sum(x[i] for x in v) / len(v):.{d}f} {u}' for i, d, u in ((0, 2, 'W'), (1, 0, 'MHz processor'), (2, 0, 'MHz graphics'))))
