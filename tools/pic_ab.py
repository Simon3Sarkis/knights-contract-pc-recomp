"""Compares the pictures of tests/input/pic_ab.txt: every one against the first of its place (0off / 0on). python tools/pic_ab.py <run>"""
import glob
import sys

from PIL import Image, ImageChops

run = sys.argv[1]
for base in sorted(glob.glob(f'work/snaps/{run}/*_0off.png') + glob.glob(f'work/snaps/{run}/*_0on.png')):
    a = Image.open(base).convert('RGB')
    for p in sorted(glob.glob(base[:base.rindex('_0')] + '_*')):
        h = ImageChops.difference(a, Image.open(p).convert('RGB')).convert('L').histogram()
        n = sum(h)
        print(f"{p.replace(chr(92), '/').split('/')[-1]:14} max {max(i for i, c in enumerate(h) if c):3}  "
              f"mean {sum(i * c for i, c in enumerate(h)) / n:.4f}  over 8: {100 * sum(h[9:]) / n:.3f} %")
