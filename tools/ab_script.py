"""Writes a test script that changes one setting back and forth during the 2004 fight, for old against new inside one run.

python tools/ab_script.py <name> <seconds> <setting>=<off>/<on> [<setting>=...]   -> tests/input/ab_<name>.txt
Play and way in are depth_2004.txt's. Read with tools/ab_2004.py --names off,on <run> (time per frame) and, on the Deck,
tools/ab_watts.py <run> (watts, processor clock)."""
import re
import sys

name, seconds = sys.argv[1], float(sys.argv[2])
sets = [re.match(r'(\w+)=([^/]+)/(.+)$', a).groups() for a in sys.argv[3:]]
src = open('tests/input/depth_2004.txt').read().replace('\r\n', '\n').split('\n')
start = next(i for i, l in enumerate(src) if 'phase: boot' in l)
play = next(i for i, l in enumerate(src) if 'phase: play' in l)
end = next(i for i, l in enumerate(src) if 'phase: end' in l)
out = [f'# {" and ".join(s[0] for s in sets)}: off and on in turns of {seconds:g} s in one fight. Made by tools/ab_script.py {" ".join(sys.argv[1:])}',
       '# Flags: --kc_start_mission=2004 --log_frame_stats=true --kc_test_full_life=true --kc_frame_rate=0 (time per frame) or 60 (watts)']
out += src[start:play + 1]
t, state, due, wait = 0, 1, 0, 0
for l in src[play + 1:end + 1]:
    m = re.match(r'\+(\d+)(\s+)(.*)', l)
    if not m:
        continue
    wait += int(m[1]); t += int(m[1])
    if re.match(r'(set vulkan_storage|log \.|log ab:)', m[3]):
        continue  # its waiting time goes to the next line
    if t >= due and 'phase' not in m[3]:
        state ^= 1; due = t + seconds * 1000
        out.append(f'+{wait:<6} set {sets[0][0]} {sets[0][1 + state]}'); wait = 0
        out += [f'+0      set {s[0]} {s[1 + state]}' for s in sets[1:]] + [f'+0      log ab: {state}']
    out.append(f'+{wait:<6} {m[3]}'); wait = 0
out += ['+500    quit', '']
open(f'tests/input/ab_{name}.txt', 'w', newline='').write('\n'.join(out))
print(f'tests/input/ab_{name}.txt: {t / 1000:.0f} s of play, {sum("log ab" in l for l in out)} turns')
