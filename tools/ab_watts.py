"""Watts and clocks per side of a switched run on the Deck (tools/ab_script.py, tools/deck/monitor.sh): ab_watts.py [--names off,on] run ...
On the PC (tools/measure_pc.ps1): the processor's watts and how many processors the game keeps busy, from readings 2.5 s or more after a change.
A monitor line averages the 4 s or so before it; it counts only if the switch had stood still for that long and 2 s more."""
import collections
import csv
import os
import re
import sys
import time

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
    if os.path.exists(f'work/meas/{run}.csv'):
        before = None
        for r in csv.DictReader(open(f'work/meas/{run}.csv', encoding='utf-8-sig')):
            t = int(r['wall_ms']) / 1000; lt = time.localtime(t); t = sec(lt.tm_hour, lt.tm_min, lt.tm_sec + t % 1)
            last = [x for x in turns if x[0] <= t]; now = (t, float(r['cpu_total_s'] or 0))
            if last and before and t <= end and t - last[-1][0] >= 2.5 and before[0] >= last[-1][0] and r['cpu_pkg_w'] and now[1]:
                got[last[-1][1]].append((float(r['cpu_pkg_w']), (now[1] - before[1]) / (now[0] - before[0])))
            before = now if now[1] else None
        for k, v in sorted(got.items()):
            print(f'{run} {names[k]:4} {len(v):3} readings: {sum(x[0] for x in v) / len(v):.1f} W processor package, {sum(x[1] for x in v) / len(v):.2f} processors busy with the game')
        continue
    for m in re.finditer(r'^t (\d+):(\d+):([\d.]+) cpu (\d+) MHz gpu (\d+)Mhz busy (\d+)% apu ([\d.]+) W', open(f'work/runs/{run}.mon.txt').read(), re.M):
        t = sec(m[1], m[2], m[3]); last = [x for x in turns if x[0] <= t]
        if last and t <= end and t - last[-1][0] >= 6.5:
            got[last[-1][1]].append((float(m[7]), int(m[4]), int(m[5])))
    for k, v in sorted(got.items()):
        print(f'{run} {names[k]:4} {len(v):3} readings: ' + ', '.join(f'{sum(x[i] for x in v) / len(v):.{d}f} {u}' for i, d, u in ((0, 2, 'W'), (1, 0, 'MHz processor'), (2, 0, 'MHz graphics'))))
