"""Old against new in turns, a run each (tools/measure_pc.ps1): python tools/ab_pairs.py old1 new1 old2 new2 ...
For each run the time per frame in play, the slowest frame of each 2 s, the processor's clock and load, and what else ran on the PC.
Then pair by pair, and the spread of each side. DISTURBED = other programs used 3 processors more than in the run's quiet quarter for 3 readings
or more, or 5 on average (the desktop, the driver and the sampler count as others, so compare the runs with each other too), or the clock moved by more than 3 % within the run: such a run is no figure, repeat it. The fight never goes twice the same way: the spread shows that."""
import csv
import statistics as st
import sys

sys.path.insert(0, 'tools')
argv, sys.argv = sys.argv[1:], sys.argv[:1]  # meas_analyze works on sys.argv when it is loaded
from meas_analyze import CPUS, frame_stats, phase_bounds  # noqa: E402

res = []
for run in argv:
    a, b = phase_bounds(f'work/runs/{run}.log')
    if a is None or b is None:
        print(f'{run}: play did not come to its end, NO FIGURE'); res.append(None); continue
    fps, worst = frame_stats(f'work/runs/{run}.log', a, b)
    prev = None; own, other, mhz, near, far, pkg = [], [], [], [], [], []
    num = lambda v: float(v) if v else None
    for r in csv.DictReader(open(f'work/meas/{run}.csv', encoding='utf-8-sig')):
        t, cpu = int(r['wall_ms']) / 1000, num(r['cpu_total_s'])
        if not a <= t <= b or cpu is None:
            prev = None; continue
        if prev and t > prev[0]:
            c = (cpu - prev[1]) / (t - prev[0]); own.append(c)
            if num(r['sys_cpu_pct']) is not None: other.append(num(r['sys_cpu_pct']) / 100 * CPUS - c)
        prev = (t, cpu)
        for l, k in ((mhz, 'cpu_mhz'), (near, 'load_8_15'), (far, 'load_16_31'), (pkg, 'cpu_pkg_w')):
            if num(r.get(k)) is not None: l.append(num(r[k]))
    if len(fps) < 10 or len(mhz) < 10:
        print(f'{run}: {len(fps)} windows, {len(mhz)} clock readings, NO FIGURE'); res.append(None); continue
    bad = []
    calm = st.quantiles(other, n=4)[0]
    if sum(o > calm + 3 for o in other) >= 3 or st.mean(other) > 5: bad.append(f'others used up to {max(other):.1f} processors')
    q = st.quantiles(mhz, n=20)
    if q[18] - q[0] > 0.03 * st.mean(mhz): bad.append(f'clock from {q[0]:.0f} to {q[18]:.0f}')
    ms = 1000 / st.mean(fps)  # windows are all 2 s long, so this is time over frames
    print(f'{run:12} {ms:6.3f} ms ({st.mean(fps):5.0f} FPS) | slowest of each 2 s: median {st.median(worst):5.1f}, max {max(worst):5.1f} ms | {st.mean(mhz):4.0f} MHz '
          f'({min(mhz):.0f}-{max(mhz):.0f}) | game {st.mean(own):.2f} processors, others {st.mean(other):.2f} | load 8-15 {st.mean(near):.0f} %, 16-31 {st.mean(far):.0f} % | '
          f'{st.mean(pkg) if pkg else 0:.0f} W{"  DISTURBED: " + "; ".join(bad) if bad else ""}')
    res.append(None if bad else (ms, st.median(worst)))
pairs = [(o, n) for o, n in zip(res[::2], res[1::2]) if o and n]
for i, (o, n) in enumerate(pairs, 1):
    print(f'pair {i}: {o[0]:.3f} -> {n[0]:.3f} ms, {100 * (n[0] / o[0] - 1):+.1f} %; slowest {o[1]:.1f} -> {n[1]:.1f} ms')
if pairs:
    for name, k in (('old', 0), ('new', 1)):
        v = [p[k][0] for p in pairs]; print(f'{name}: {st.mean(v):.3f} ms, from {min(v):.3f} to {max(v):.3f}')
    d = [100 * (n[0] / o[0] - 1) for o, n in pairs]
    print(f'change: {st.mean(d):+.1f} % time per frame, from {min(d):+.1f} to {max(d):+.1f} % in {len(d)} pairs of {len(res) // 2}')
