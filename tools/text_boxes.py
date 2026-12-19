"""Boxes of the bright text (and other bright 2D marks) in game frames, as fractions of the picture.

    python tools/text_boxes.py work/snaps/hud219/h01_menu.png [...] [--union]

White text (every channel >= 215) and the game's warm highlighted text (red >= 225, green >= 140,
blue < 120: NOW LOADING..., amber prompts) are dilated so the letters of one line join, then each
connected group with enough pixels is one box. --union adds the union of each frame's boxes.
For the overlay's HUD areas (NOTES 33): measured on the game's own frames, not guessed.
"""
import sys

import numpy as np
from PIL import Image
from scipy import ndimage


def boxes(path, min_pixels=60):
    im = np.asarray(Image.open(path).convert('RGB')).astype(int)
    h, w, _ = im.shape
    r, g, b = im[..., 0], im[..., 1], im[..., 2]
    mask = (im.min(2) >= 215) | ((r >= 225) & (g >= 140) & (b < 120))
    # join letters and words of a line (about a letter wide), not lines of different rows
    sx, sy = max(3, w // 90), max(2, h // 160)
    grown = ndimage.binary_dilation(mask, structure=np.ones((sy * 2 + 1, sx * 2 + 1), bool))
    labels, n = ndimage.label(grown)
    out = []
    for i, sl in enumerate(ndimage.find_objects(labels), 1):
        if sl is None:
            continue
        count = int(mask[sl][labels[sl] == i].sum())
        if count < min_pixels * (w * h) / (1280 * 720):
            continue
        y0, y1 = sl[0].start, sl[0].stop
        x0, x1 = sl[1].start, sl[1].stop
        out.append((x0 / w, y0 / h, x1 / w, y1 / h, count))
    return sorted(out, key=lambda b: (b[1], b[0]))


def main():
    union = '--union' in sys.argv
    for path in [a for a in sys.argv[1:] if not a.startswith('--')]:
        bs = boxes(path)
        print(path)
        for x0, y0, x1, y1, c in bs:
            print(f'  {x0:.3f},{y0:.3f} - {x1:.3f},{y1:.3f}  ({c} px)')
        if union and bs:
            print(f'  union {min(b[0] for b in bs):.3f},{min(b[1] for b in bs):.3f} - '
                  f'{max(b[2] for b in bs):.3f},{max(b[3] for b in bs):.3f}')


if __name__ == '__main__':
    main()
