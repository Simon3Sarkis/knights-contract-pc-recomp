"""Summarise eu-stack samples from tools/deck/stacksample.sh: per thread, how many samples it was waiting
(futex / poll / nanosleep / sched_yield at the top), and for the others which frames show most often.

Usage: python tools/stack_summary.py <samples file> [threads to show, default 8] [frames per thread, default 6]
The <samples>.threads file (tid name) from stacksample.sh names the threads.
"""
import collections
import re
import sys

path = sys.argv[1]
show = int(sys.argv[2]) if len(sys.argv) > 2 else 8
per = int(sys.argv[3]) if len(sys.argv) > 3 else 6
names = {}
try:
    for line in open(path + '.threads', encoding='utf-8', errors='replace'):
        tid, _, name = line.strip().partition(' ')
        names[tid] = name
except OSError:
    pass

WAIT = re.compile(r'futex|__lll_lock_wait|pthread_cond_(timed)?wait|epoll_wait|poll\b|__poll|nanosleep|'
                  r'clock_nanosleep|sched_yield|select|sem_(timed)?wait|syscall$|__GI___ioctl|read$|'
                  r'do_futex_wait|__new_sem_wait')
samples = 0
stacks = collections.defaultdict(list)  # tid -> list of frame lists
tid = None
frames = None
for line in open(path, encoding='utf-8', errors='replace'):
    if line.startswith('=== sample'):
        samples += 1
        continue
    m = re.match(r'TID (\d+):', line)
    if m:
        tid = m.group(1)
        frames = []
        stacks[tid].append(frames)
        continue
    m = re.match(r'#\d+\s+0x[0-9a-f]+\s*(.*)', line.strip())
    if m and frames is not None:
        frames.append(m.group(1).strip() or '??')

rows = []
for tid, sl in stacks.items():
    waiting = sum(1 for f in sl if f and WAIT.search(f[0]))
    rows.append((len(sl) - waiting, waiting, tid, sl))
rows.sort(reverse=True)
print(f'{samples} samples, {len(stacks)} threads')
for running, waiting, tid, sl in rows[:show]:
    print(f'\n{tid} {names.get(tid, "?")}: running {running}, waiting {waiting}')
    count = collections.Counter()
    for f in sl:
        if f and not WAIT.search(f[0]):
            # the innermost guest function (sub_...) and the innermost frame
            guest = next((x for x in f if x.startswith('sub_')), '-')
            count[(f[0][:60], guest)] += 1
    for (top, guest), n in count.most_common(per):
        print(f'  {n:3d}  {top:60s}  guest {guest}')
