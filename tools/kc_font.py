"""The game's own font, read from the player's files: FOT-Rodin Pro DB, Scaleform compacted font
(GFX_DefineCompactedFont, tag 1005) in FS/ui/gfxfontlib_jp/gfxfontlib.gfx ($test_font01, the font of the
HUD's and menus' text fields). Renders a line of text to a PNG, as a proof that the outlines decode (the
performance overlay's text, NOTES 33). Nothing is written next to the game; the picture goes to work/.

    python tools/kc_font.py "60 FPS  16.7 ms" work/snaps/kc_font_test.png [--px 32] [--color f9b94f]

Format (decoded 2026-12-19 from '-', '.', '1', checked by byte counts on every glyph):
  after the name: flags u16, nominal size u16 (256 units), ascent s16, descent s16, leading s16,
  glyph count u32, glyph table offset u32 (from the end of these fields), two u32 more;
  table: glyph count x {code u16, advance u16, data offset u32 (from the name's first byte)};
  glyph: bounds xmin, ymin, xmax, ymax (SInt15), contour count (UInt15), per contour: move-to x, y
  (SInt15), edge count (UInt15 >> 2), edges. y grows down, baseline 0.
  SInt15 / UInt15: an even first byte is a 1-byte value (>> 1), an odd one a 2-byte little-endian value
  (>> 1). Edges: the low 4 bits of the first byte are the type: 0 / 1 horizontal line dx (12 / 20 bits),
  2 / 3 vertical dy (12 / 20), 4-7 line dx, dy (6, 10, 14, 18 bits each), 8-13 quadratic curve
  control dx, dy then anchor dx, dy relative to the control (5, 7, 9, 11, 13, 15 bits each); signed
  fields after the type, low bits first, in 2 + type-dependent bytes.
"""
import struct
import sys

from PIL import Image, ImageChops, ImageDraw

sys.path.insert(0, __import__('os').path.dirname(__file__))
from gfx_dump import load  # noqa: E402

FONT = 'game/finalizedXbox360/FS/ui/gfxfontlib_jp/gfxfontlib.gfx'
NAME = b'FOT-Rodin Pro DB\0'

# Edge type -> (bytes, fields, bits per field)
EDGES = {0: (2, 1, 12), 1: (3, 1, 20), 2: (2, 1, 12), 3: (3, 1, 20),
         4: (2, 2, 6), 5: (3, 2, 10), 6: (4, 2, 14), 7: (5, 2, 18),
         8: (3, 4, 5), 9: (4, 4, 7), 10: (5, 4, 9), 11: (6, 4, 11), 12: (7, 4, 13), 13: (8, 4, 15)}


def sext(v, n):
    return v - (1 << n) if v & (1 << (n - 1)) else v


class Font:
    def __init__(self, path=FONT):
        _, self.b = load(path)
        b = self.b
        self.base = b.find(NAME)
        p = self.base + len(NAME)
        self.flags, self.nominal, self.ascent, self.descent, self.leading = struct.unpack_from('<HHhhh', b, p)
        count, table = struct.unpack_from('<II', b, p + 10)
        t = p + 18 + table
        self.glyphs = {}
        for i in range(count):
            code, adv, off = struct.unpack_from('<HHI', b, t + 8 * i)
            self.glyphs[code] = (adv, off)

    def s15(self, p):
        b0 = self.b[p]
        if b0 & 1:
            return struct.unpack_from('<h', self.b, p)[0] >> 1, p + 2
        return struct.unpack_from('<b', self.b, p)[0] >> 1, p + 1

    def u15(self, p):
        b0 = self.b[p]
        if b0 & 1:
            return struct.unpack_from('<H', self.b, p)[0] >> 1, p + 2
        return b0 >> 1, p + 1

    def contours(self, code):
        """Polylines (curves flattened) in font units."""
        adv, off = self.glyphs[code]
        p = self.base + off
        bounds = []
        for _ in range(4):
            v, p = self.s15(p)
            bounds.append(v)
        n, p = self.u15(p)
        out = []
        for _ in range(n):
            x, p = self.s15(p)
            y, p = self.s15(p)
            e, p = self.u15(p)
            e >>= 2
            pts = [(x, y)]
            for _ in range(e):
                t = self.b[p] & 15
                size, fields, bits = EDGES[t]
                v = int.from_bytes(self.b[p:p + size], 'little') >> 4
                p += size
                f = [sext((v >> (bits * k)) & ((1 << bits) - 1), bits) for k in range(fields)]
                if t in (0, 1):
                    x += f[0]
                    pts.append((x, y))
                elif t in (2, 3):
                    y += f[0]
                    pts.append((x, y))
                elif t <= 7:
                    x += f[0]
                    y += f[1]
                    pts.append((x, y))
                else:
                    cx, cy = x + f[0], y + f[1]
                    ax, ay = cx + f[2], cy + f[3]
                    for s in range(1, 9):
                        u = s / 8
                        pts.append(((1 - u) ** 2 * x + 2 * (1 - u) * u * cx + u * u * ax,
                                    (1 - u) ** 2 * y + 2 * (1 - u) * u * cy + u * u * ay))
                    x, y = ax, ay
            out.append(pts)
        return adv, bounds, out


def render(text, px=32, color=(255, 255, 255), pad=8):
    f = Font()
    scale = px / f.nominal
    width = int(sum(f.glyphs.get(ord(c), f.glyphs[ord('?')])[0] for c in text) * scale) + 2 * pad
    height = int((f.ascent + f.descent) * scale) + 2 * pad
    ss = 4  # supersampling
    mask = Image.new('L', (width * ss, height * ss), 0)
    pen = pad * ss
    base_y = (pad + f.ascent * scale) * ss
    for c in text:
        code = ord(c) if ord(c) in f.glyphs else ord('?')
        adv, _, cs = f.contours(code)
        for pts in cs:
            if len(pts) < 3:
                continue
            layer = Image.new('L', mask.size, 0)
            ImageDraw.Draw(layer).polygon([(pen + x * scale * ss, base_y + y * scale * ss) for x, y in pts], fill=255)
            mask = ImageChops.logical_xor(mask.convert('1'), layer.convert('1')).convert('L')  # even-odd
        pen += adv * scale * ss
    mask = mask.resize((width, height), Image.LANCZOS)
    img = Image.new('RGBA', (width, height), color + (0,))
    img.putalpha(mask)
    return img


def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    px = int(sys.argv[sys.argv.index('--px') + 1]) if '--px' in sys.argv else 32
    col = sys.argv[sys.argv.index('--color') + 1] if '--color' in sys.argv else 'ffffff'
    color = tuple(int(col[i:i + 2], 16) for i in (0, 2, 4))
    img = render(args[0], px, color)
    bg = Image.new('RGBA', img.size, (20, 20, 24, 255))
    bg.alpha_composite(img)
    bg.convert('RGB').save(args[1])
    f = Font()
    print(f'{args[1]}: {img.size[0]}x{img.size[1]}; font flags {f.flags:#x} nominal {f.nominal} ascent '
          f'{f.ascent} descent {f.descent} leading {f.leading}, {len(f.glyphs)} glyphs')


if __name__ == '__main__':
    main()
