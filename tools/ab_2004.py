"""Reads runs of tests/input/ab_2004.txt: the mean GPU-thread frame time for each setting of the two switches.
Only the frame stats windows that lie wholly inside one 5 s stretch count, without the first 300 ms after a change.
python tools/ab_2004.py [--names off,on] run1 run2 ..."""
import datetime
import re
import statistics
import sys

NAMES = ['stock', 'stencil', 'loads', 'both']
WINDOW = 2.0


def stamp(line):
    m = re.match(r'\[(\S+ \S+?)\]', line)
    return datetime.datetime.fromisoformat(m[1]).timestamp() if m else None


args = sys.argv[1:]
if args[0] == '--names':  # what 0, 1, ... stand for
    NAMES = args[1].split(',')
    args = args[2:]
total = [[] for _ in NAMES]
for run in args:
    got = [[] for _ in NAMES]
    state = since = None
    for line in open(f'work/runs/{run}.log', encoding='utf-8', errors='replace'):
        if m := re.search(r'\bab: (\d)', line):
            state, since = int(m[1]), stamp(line)
        elif 'phase: end' in line:
            state = None
        elif state is not None and (m := re.search(r'frame stats\] ([\d.]+) fps, avg ([\d.]+) ms', line)):
            if stamp(line) - WINDOW >= since + 0.3:
                got[state].append(float(m[2]))
    for i, name in enumerate(NAMES):
        total[i] += got[i]
        if got[i]:
            print(f'{run} {name:8} {len(got[i]):3} windows, {statistics.mean(got[i]):6.2f} ms, median {statistics.median(got[i]):6.2f}')
for i, name in enumerate(NAMES):
    if total[i]:
        ms = statistics.mean(total[i])
        print(f'all {name:8} {len(total[i]):3} windows, {ms:6.2f} ms = {1000 / ms:.1f} FPS, median {statistics.median(total[i]):6.2f}')
