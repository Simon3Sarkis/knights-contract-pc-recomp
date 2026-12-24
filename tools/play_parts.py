"""Deck runs whose scene can change on the way (fight_103.txt): speed and watts of each part between two pictures, so that parts whose
picture doesn't show the fight can be left out. python tools/play_parts.py [--parts f012,f024,...] run [run ...]
A part is named after the picture at its end. --parts: the mean over these parts only, for every run."""
import re
import sys

a = sys.argv[1:]
want = None
if a[:1] == ['--parts']:
    want = a[1].split(','); a = a[2:]
sec = lambda h, m, s: int(h) * 3600 + int(m) * 60 + float(s)
mean = lambda v: sum(v) / len(v) if v else float('nan')


def show(name, w, p):
    held = sum(x[1] >= 59.5 for x in w) / len(w) if w else 0
    return (f'{name:22} {len(w):3} x 2 s {mean([x[2] for x in w]):6.2f} ms {1000 / mean([x[2] for x in w]) if w else 0:5.1f} FPS, worst {max([x[3] for x in w], default=0):5.1f} ms, '
            f'60 held {held:4.0%} | {len(p):2} power: {mean([x[1] for x in p]):5.2f} W, processor {mean([x[2] for x in p]):4.0f} MHz, graphics {mean([x[3] for x in p]):4.0f} MHz {mean([x[4] for x in p]):3.0f} % busy, main thread {mean([x[5] for x in p]):3.0f} %')


for run in a:
    win, marks, start, end = [], [], None, None
    for l in open(f'work/runs/{run}.log', errors='replace'):
        m = re.match(r'\[\S+ (\d+):(\d+):([\d.]+)\]', l)
        if not m:
            continue
        t = sec(*m.groups())
        if 'phase: play' in l: start = t
        elif 'phase: end' in l: end = t; marks.append((t, 'd_end'))
        elif start and not end and (s := re.search(r'input_script: t=.*: snap (\w+)', l)): marks.append((t, s[1]))
        elif start and not end and (s := re.search(r'frame stats\] ([\d.]+) fps, avg ([\d.]+) ms, worst ([\d.]+) ms', l)): win.append((t, *map(float, s.groups())))
    if not start or not end:
        print(f'{run}: no play'); continue
    pw = []
    for b in open(f'work/runs/{run}.mon.txt').read().split('\nt ' )[0:]:
        m = re.match(r'(?:t )?(\d+):(\d+):([\d.]+) cpu (\d+) MHz gpu (\d+)Mhz busy (\d+)% apu ([\d.]+) W', b)
        if m:
            mt = re.search(r'([\d.]+)% cpu\d+ \[HX\]_Main', b)
            pw.append((sec(*m.groups()[:3]), float(m[7]), int(m[4]), int(m[5]), int(m[6]), float(mt[1]) if mt else 0))
    last, aw, ap = start, [], []
    marks = sorted({n: t for t, n in marks}.items(), key=lambda x: x[1])
    for n, t in marks:
        if t - last < 3: last = t; continue
        # a window covers the 2 s before its line, a power line the 4 s before it
        w = [x for x in win if last <= x[0] - 2 and x[0] <= t]; p = [x for x in pw if last <= x[0] - 4 and x[0] <= t]
        if want is None: print('  ' + show(n, w, p))
        if want is None or n in want: aw += w; ap += p
        last = t
    print(show(run, aw, ap))
