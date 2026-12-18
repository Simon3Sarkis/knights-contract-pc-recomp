"""Stutter numbers from a run log made with --debug_log_frame_timing and --log_frame_stats.

Usage: python tools/hitch_report.py work/runs/<name>.log [--target-ms 33.3]
Per input-script phase ("log phase: x" lines; before the first one: "start"): frames, frames over 2x
the target (hitches, default target 33.3 ms = 30 FPS), the worst frame, pipelines built during play
("[first use] ... pipeline took" lines) and frames held back for a pipeline. Also the shader
preparation line and how many stored pipelines were built at start.
"""
import re
import sys
import collections

path = sys.argv[1]
target = 33.3
if '--target-ms' in sys.argv:
    target = float(sys.argv[sys.argv.index('--target-ms') + 1])
phase = 'start'
order = ['start']
st = collections.defaultdict(lambda: {'frames': 0, 'hitch': 0, 'worst': 0.0, 'built': 0,
                                      'held': 0, 'worst_build': 0.0, 'hitch_ms': []})
prep = []
for line in open(path, encoding='utf-8', errors='replace'):
    m = re.search(r'input_script: .*phase: (\S+)', line)
    if m:
        phase = m.group(1)
        if phase not in order:
            order.append(phase)
        continue
    m = re.search(r'\[frame cpu\] \d+ interval_us=(\d+)', line)
    if m:
        ms = int(m.group(1)) / 1000
        s = st[phase]
        s['frames'] += 1
        s['worst'] = max(s['worst'], ms)
        if ms > 2 * target:
            s['hitch'] += 1
            s['hitch_ms'].append(round(ms))
        continue
    m = re.search(r'\[first use\] (?:placeholder|background|blocking)?\s*pipeline took ([\d.]+) ms', line)
    if m:
        st[phase]['built'] += 1
        st[phase]['worst_build'] = max(st[phase]['worst_build'], float(m.group(1)))
        continue
    if '[first use] frame held back' in line:
        st[phase]['held'] += 1
        continue
    if 'shader preparation:' in line or re.search(r'[Pp]ipeline.*(from storage|stored pipelines)', line):
        prep.append(line.strip()[line.find(']', 30) + 2:][:200])
for p in prep[:6]:
    print(p)
tot = collections.Counter()
print(f'{"phase":14s} {"frames":>7s} {"hitches":>7s} {"worst ms":>8s} {"pipelines built":>15s} {"held":>5s}')
for ph in order:
    s = st[ph]
    if not s['frames'] and not s['built']:
        continue
    print(f'{ph:14s} {s["frames"]:7d} {s["hitch"]:7d} {s["worst"]:8.0f} {s["built"]:15d} {s["held"]:5d}'
          + (f'   hitches: {s["hitch_ms"][:12]}' if s['hitch_ms'] else ''))
    for k in ('frames', 'hitch', 'built', 'held'):
        tot[k] += s[k]
print(f'{"all":14s} {tot["frames"]:7d} {tot["hitch"]:7d} {"":8s} {tot["built"]:15d} {tot["held"]:5d}')
