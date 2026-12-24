"""Puts the pictures of two runs of tests/input/rates.txt side by side: rates_cmp.py <run at 60> <run unlocked>
-> work/snaps/rates_scenes.png and rates_moves.png (first run above, second below), and how far apart each pair is."""
import glob
import os
import sys

from PIL import Image, ImageChops, ImageDraw

a, b = sys.argv[1:3]
names = [os.path.basename(p) for p in sorted(glob.glob(f'work/snaps/{a}/*.png'))]
for kind, cols in (('c', 5), ('m', 8)):
    some = [n for n in names if n[0] == kind and os.path.exists(f'work/snaps/{b}/{n}')]
    W, H = 384, 216
    sheet = Image.new('RGB', (cols * W, -(-len(some) // cols) * 2 * H + 1))
    for i, n in enumerate(some):
        pair = [Image.open(f'work/snaps/{r}/{n}').convert('RGB').resize((W, H)) for r in (a, b)]
        d = ImageChops.difference(*pair).convert('L').histogram()
        far = sum(k * c for k, c in enumerate(d)) / sum(d)
        for k, im in enumerate(pair):
            ImageDraw.Draw(im).text((4, 3), f'{n[:-4]} {(a, b)[k]}' + (f' diff {far:.1f}' if k else ''), fill=(255, 255, 0))
            sheet.paste(im, (i % cols * W, (i // cols * 2 + k) * H))
        print(f'{n[:-4]:16} mean difference {far:5.1f} of 255')
    out = f"work/snaps/rates_{'scenes' if kind == 'c' else 'moves'}.png"
    sheet.save(out)
    print(out, len(some), 'pairs')
