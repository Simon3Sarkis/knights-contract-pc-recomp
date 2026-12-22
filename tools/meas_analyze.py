"""Summarise a PC measurement (tools/measure_pc.ps1): gameplay GPU busy % / board W / CPU cores / RAPL W.

Usage: meas_analyze.py <run> [<run> ...]
(and the game's own frame stats over the same window). Reads work/meas/<run>.csv and work/runs/<run>.log, finds the input script's play phase from the log's
`input_script: ... phase: play` / `phase: end` markers (local-time timestamps), and averages the sampler
rows in that window. CPU cores = delta TotalProcessorTime / delta wall time (32 logical CPUs).
OTHER PROGRAMS: seconds in which the rest of the PC used more than BUSY cores (whole CPU less the game's own). A run with
them is no clean result (late120_off, 2026-12-22: 17-60 FPS for 20 s, and it was not the game); the FPS without them follow.
"""
import csv, statistics, os, sys, re, datetime

BUSY = 6.0  # cores; the desktop, the sampler and the driver stay under it
CPUS = 32

def parse_log_time(s):
    m = re.match(r'\[(\d{4}-\d{2}-\d{2}) (\d{2}:\d{2}:\d{2})\.(\d{3})\]', s)
    if not m:
        return None
    d = datetime.datetime.strptime(f'{m[1]} {m[2]}', '%Y-%m-%d %H:%M:%S')
    d = d.replace(microsecond=int(m[3]) * 1000)
    return d.timestamp()

def phase_bounds(path):
    start = end = None
    try:
        for line in open(path, encoding='utf-8', errors='replace'):
            if 'phase: play' in line:
                start = parse_log_time(line) or start
            elif 'phase: end' in line:
                end = parse_log_time(line) or end
    except OSError:
        pass
    return start, end

def frame_stats(path, start, end, skip=()):
    fps, worst = [], []
    try:
        for line in open(path, encoding='utf-8', errors='replace'):
            k = re.search(r'\[frame stats\] ([\d.]+) fps, avg [\d.]+ ms, worst ([\d.]+)', line)
            t = parse_log_time(line) if k else None
            if t and start and t >= start + 2 and (end is None or t <= end):
                # a line covers the 2 s before it
                if any(t - 2.5 <= b <= t + 0.5 for b in skip):
                    continue
                fps.append(float(k[1])); worst.append(float(k[2]))
    except OSError:
        pass
    return fps, worst

for run in sys.argv[1:]:
    csv_path = f'work/meas/{run}.csv'
    log_path = f'work/runs/{run}.log'
    if not os.path.exists(csv_path):
        print(run, 'missing csv'); continue
    rows = [r for r in csv.reader(open(csv_path, encoding='utf-8', errors='replace')) if r and r[0].strip().isdigit()]
    start, end = phase_bounds(log_path)
    if start is None:
        print(run, 'no play phase in log; using last 60 s'); start = None
    data, busy = [], []
    prev = None
    for r in rows:
        t = int(r[0]); wall = int(r[1])
        if start is not None:
            if wall < start * 1000:
                prev = None; continue
            if end is not None and wall > end * 1000:
                continue
        try:
            cpu = float(r[2])
        except ValueError:
            continue
        f = lambda i: float(r[i]) if len(r) > i and r[i].strip() else None
        cores = None
        if prev and 0 < (wall - prev[0]) < 5000:
            cores = (cpu - prev[1]) / ((wall - prev[0]) / 1000.0)
        prev = (wall, cpu)
        if cores is not None and f(7) is not None and f(7) / 100 * CPUS - cores > BUSY:
            busy.append((wall / 1000, f(7) / 100 * CPUS - cores))
        data.append(dict(gpu=f(3), pw=f(4), vram=f(5), clk=f(6), sysc=f(7), pkg=f(8), cores=cores))
    if not data:
        print(run, 'no samples'); continue
    def m(k):
        v = [x[k] for x in data if x[k] is not None]
        return statistics.mean(v) if v else float('nan')
    cores = [x['cores'] for x in data if x['cores'] is not None]
    print('%-18s n=%3d play: gpu %.0f%% %.1f W | vram %.0f MB clk %.0f MHz | CPU %.2f cores | sysCPU %.0f%% | pkg %.1f W' % (
        run, len(data), m('gpu'), m('pw'), m('vram'), m('clk'),
        statistics.mean(cores) if cores else float('nan'), m('sysc'), m('pkg')))
    fps, worst = frame_stats(log_path, start, end)
    if fps:
        print('%-18s fps mean %.1f median %.1f min %.1f max %.1f | worst frame %.1f ms' % (
            '', statistics.mean(fps), statistics.median(fps), min(fps), max(fps), max(worst)))
    if busy:
        hm = lambda t: datetime.datetime.fromtimestamp(t).strftime('%H:%M:%S')
        print('%-18s OTHER PROGRAMS busy in %d of %d samples, %s to %s, up to %.0f cores' % (
            '', len(busy), len(data), hm(busy[0][0]), hm(busy[-1][0]), max(b[1] for b in busy)))
        fps, worst = frame_stats(log_path, start, end, [b[0] for b in busy])
        if fps:
            print('%-18s without them: fps mean %.1f min %.1f max %.1f | worst frame %.1f ms | %d windows' % (
                '', statistics.mean(fps), min(fps), max(fps), max(worst), len(fps)))
