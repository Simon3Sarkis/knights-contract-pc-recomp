"""Summary of a vulkan_gpu_timestamp_trace_frames trace: trace_report.py <run>

Per traced frame: the span, the time covered by any interval (union) and the idle time inside the span;
per bucket the summed and the exclusive (union) time; the costliest draws by shader pair.
"""
import collections, re, sys

log = open(f'work/runs/{sys.argv[1]}.log', encoding='utf-8', errors='replace').read().splitlines()
frames, cur = [], None
for l in log:
    m = re.search(r'GPU timestamp trace: frame=(\d+) .*span_us=(\d+)', l)
    if m:
        cur = {'frame': int(m[1]), 'span': int(m[2]), 'iv': []}
        frames.append(cur)
        continue
    m = re.search(r'\] (\w+) start=(-?\d+) end=(-?\d+) dur=(-?\d+) vs=(\w+) ps=(\w+) verts=(\d+)', l)
    if m and cur is not None:
        cur['iv'].append((m[1], int(m[2]), int(m[3]), int(m[4]), m[5], m[6], int(m[7])))


def union(iv):
    tot, end = 0, None
    for s, e in sorted((a, b) for a, b in iv if b > a):
        if end is None or s > end:
            tot += e - s
            end = e
        elif e > end:
            tot += e - end
            end = e
    return tot


draws = collections.defaultdict(lambda: [0, 0])
for f in frames:
    iv = f['iv']
    cov = union([(x[1], x[2]) for x in iv])
    print(f"frame {f['frame']}: span {f['span']} us, covered {cov} us, idle inside {f['span'] - cov} us, {len(iv)} intervals")
    byb = collections.defaultdict(list)
    for x in iv:
        byb[x[0]].append((x[1], x[2]))
    for b, lst in sorted(byb.items(), key=lambda kv: -union(kv[1])):
        print(f"   {b:20s} n {len(lst):4d}  sum {sum(e - s for s, e in lst):6d}  union {union(lst):6d} us")
    for x in iv:
        if x[0] == 'Main':
            d = draws[(x[4], x[5])]
            d[0] += x[3]
            d[1] += 1
print('costliest Main shader pairs (us over all traced frames, count):')
for k, v in sorted(draws.items(), key=lambda kv: -kv[1][0])[:12]:
    print(f'   vs {k[0]} ps {k[1]}  {v[0]:6d} us  n {v[1]}')
