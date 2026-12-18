"""Same-spot snaps at a higher internal resolution against the 1x run: resdiff.py <ref_run> <run> [snap...]

For each snap (default: every .png in both runs) the high-resolution picture is scaled down to the
reference size (box filter) and compared:
  all       mean absolute difference per channel over the whole picture
  right/bot mean difference in the last 8 columns / rows (at the reference size) - edge artifacts
  line      the strongest single column / row of the high-resolution picture against its neighbours
            (mean |c - (left+right)/2|, as a multiple of the picture's median), e.g. the 2x line at x 2477
Writes <run>/<snap>_res.png (the difference, x8) for the worst snap.
"""
import os
import sys

import numpy as np
from PIL import Image


def lines(px):
    """Per column and per row: how much it differs from the average of its two neighbours."""
    c = np.abs(px[:, 1:-1] - (px[:, :-2] + px[:, 2:]) / 2).mean(axis=(0, 2))
    r = np.abs(px[1:-1] - (px[:-2] + px[2:]) / 2).mean(axis=(1, 2))
    return c, r


ref_run, run = sys.argv[1], sys.argv[2]
names = sys.argv[3:] or sorted(n[:-4] for n in os.listdir(f'work/snaps/{run}')
                               if n.endswith('.png') and not n.endswith(('_diff.png', '_res.png'))
                               and os.path.exists(f'work/snaps/{ref_run}/{n}'))
worst = (0, None, None)
for name in names:
    a = Image.open(f'work/snaps/{ref_run}/{name}.png').convert('RGB')
    bi = Image.open(f'work/snaps/{run}/{name}.png').convert('RGB')
    b = bi.resize(a.size, Image.BOX)
    pa, pb = np.asarray(a, np.float32), np.asarray(b, np.float32)
    d = np.abs(pa - pb)
    hi = np.asarray(bi, np.float32)
    c, r = lines(hi)
    cm, rm = max(np.median(c), 0.5), max(np.median(r), 0.5)
    ci, ri = int(c.argmax()), int(r.argmax())
    print(f'{name}: {bi.size[0]}x{bi.size[1]} all {d.mean():.2f}  right {d[:, -8:].mean():.2f}'
          f'  bot {d[-8:].mean():.2f}  interior {d[8:-8, 8:-8].mean():.2f}'
          f'  col x{ci + 1} {c[ci] / cm:.1f}x  row y{ri + 1} {r[ri] / rm:.1f}x'
          f'  (1x ref: col {lines(pa)[0].max() / max(np.median(lines(pa)[0]), 0.5):.1f}x)')
    if d.mean() > worst[0]:
        worst = (d.mean(), name, d)
if worst[1]:
    Image.fromarray(np.clip(worst[2] * 8, 0, 255).astype(np.uint8)).save(f'work/snaps/{run}/{worst[1]}_res.png')
