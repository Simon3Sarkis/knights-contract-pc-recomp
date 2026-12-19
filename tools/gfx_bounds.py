"""Where a Scaleform movie (.gfx) draws: the box each top-level object covers on the stage, over all frames.

    python tools/gfx_bounds.py game/finalizedXbox360/FS/ui/indicator/indicator_trap_gh.gfx [--frames]

For the performance overlay's HUD map (NOTES 33): every object placed on the movie's root timeline, its
name, and the union of where it is drawn over the root's frames (and its own frames), in stage pixels
(1280x720 here) and as fractions of the stage. Characters imported from another movie (ImportAssets2) are
looked up in that movie. Conservative: an object that slides in from off stage counts where it passes,
clipped to the stage. Reads only.
"""
import os
import struct
import sys
import zlib

sys.path.insert(0, os.path.dirname(__file__))
from gfx_dump import load, tags, cstr  # noqa: E402


class Bits:
    def __init__(self, b, at):
        self.b, self.pos = b, at * 8

    def u(self, n):
        v = 0
        for _ in range(n):
            v = (v << 1) | ((self.b[self.pos >> 3] >> (7 - (self.pos & 7))) & 1)
            self.pos += 1
        return v

    def s(self, n):
        if n == 0:
            return 0
        v = self.u(n)
        return v - (1 << n) if v & (1 << (n - 1)) else v

    def end(self):
        return (self.pos + 7) // 8


def rect(b, at):
    r = Bits(b, at)
    n = r.u(5)
    x0, x1, y0, y1 = r.s(n), r.s(n), r.s(n), r.s(n)
    return (x0, y0, x1, y1), r.end()


def matrix(b, at):
    r = Bits(b, at)
    sx = sy = 1.0
    r0 = r1 = 0.0
    if r.u(1):
        n = r.u(5)
        sx, sy = r.s(n) / 65536.0, r.s(n) / 65536.0
    if r.u(1):
        n = r.u(5)
        r0, r1 = r.s(n) / 65536.0, r.s(n) / 65536.0
    n = r.u(5)
    tx, ty = r.s(n), r.s(n)
    return (sx, r0, r1, sy, tx, ty), r.end()


IDENT = (1.0, 0.0, 0.0, 1.0, 0, 0)


def mul(a, m):  # apply m then a (a = parent)
    sx, r0, r1, sy, tx, ty = m
    asx, ar0, ar1, asy, atx, aty = a
    return (asx * sx + ar1 * r0, ar0 * sx + asy * r0, asx * r1 + ar1 * sy, ar0 * r1 + asy * sy,
            asx * tx + ar1 * ty + atx, ar0 * tx + asy * ty + aty)


def xform(m, box):
    sx, r0, r1, sy, tx, ty = m
    x0, y0, x1, y1 = box
    pts = [(sx * x + r1 * y + tx, r0 * x + sy * y + ty) for x in (x0, x1) for y in (y0, y1)]
    return (min(p[0] for p in pts), min(p[1] for p in pts), max(p[0] for p in pts), max(p[1] for p in pts))


def union(a, c):
    if a is None:
        return c
    if c is None:
        return a
    return (min(a[0], c[0]), min(a[1], c[1]), max(a[2], c[2]), max(a[3], c[3]))


class Movie:
    cache = {}

    def __init__(self, path):
        self.path = path
        hdr, self.b = load(path)
        self.stage, at = rect(self.b, 0)
        self.root_at = at + 4
        self.shapes = {}   # id -> box
        self.sprites = {}  # id -> (start, end)
        self.imports = {}  # id -> (url, name)
        self.exports = {}  # name -> id
        self.scan(self.root_at, len(self.b))
        self.memo = {}

    def scan(self, at, end):
        b = self.b
        for code, start, data, ln in tags(b, at, end):
            if code in (2, 22, 32, 83, 46, 84):
                cid = struct.unpack_from('<H', b, data)[0]
                self.shapes[cid] = rect(b, data + 2)[0]
            elif code in (37, 11, 33):
                cid = struct.unpack_from('<H', b, data)[0]
                self.shapes[cid] = rect(b, data + 2)[0]
            elif code == 39:
                cid = struct.unpack_from('<H', b, data)[0]
                self.sprites[cid] = (data + 4, data + ln)
            elif code == 56:
                n = struct.unpack_from('<H', b, data)[0]
                p = data + 2
                for _ in range(n):
                    cid = struct.unpack_from('<H', b, p)[0]
                    s, p = cstr(b, p + 2)
                    self.exports[s] = cid
            elif code in (57, 71):
                url, p = cstr(b, data)
                if code == 71:
                    p += 2
                n = struct.unpack_from('<H', b, p)[0]
                p += 2
                for _ in range(n):
                    cid = struct.unpack_from('<H', b, p)[0]
                    s, p = cstr(b, p + 2)
                    self.imports[cid] = (url, s)

    def char_box(self, cid, seen=()):
        if cid in self.memo:
            return self.memo[cid]
        box = None
        if cid in self.shapes:
            box = self.shapes[cid]
        elif cid in self.sprites and cid not in seen:
            per, _ = self.timeline(*self.sprites[cid], seen + (cid,))
            for v in per.values():
                box = union(box, v[1])
        elif cid in self.imports:
            url, name = self.imports[cid]
            other = os.path.join(os.path.dirname(self.path), os.path.splitext(url)[0] + '.gfx')
            if os.path.exists(other):
                m = Movie.cache.get(other) or Movie(other)
                Movie.cache[other] = m
                if name in m.exports:
                    box = m.char_box(m.exports[name])
        self.memo[cid] = box
        return box

    def timeline(self, at, end, seen=()):
        """Per depth: (names, union box over frames, char ids) in this timeline's space."""
        b = self.b
        disp = {}  # depth -> [cid, matrix, name]
        per = {}
        frames = 0

        def account():
            for d, (cid, m, nm) in disp.items():
                cb = self.char_box(cid, seen) if cid is not None else None
                if cb is None:
                    continue
                names, box, ids = per.get(d, (set(), None, set()))
                if nm:
                    names.add(nm)
                ids.add(cid)
                per[d] = (names, union(box, xform(m, cb)), ids)

        for code, start, data, ln in tags(b, at, end):
            if code == 1:
                frames += 1
                account()
            elif code in (26, 70):
                flags = b[data]
                p = data + 1
                flags2 = 0
                if code == 70:
                    flags2 = b[p]
                    p += 1
                depth = struct.unpack_from('<H', b, p)[0]
                p += 2
                if code == 70 and (flags2 & 0x08 or (flags2 & 0x10 and flags & 0x02)):
                    _, p = cstr(b, p)
                cur = disp.get(depth, [None, IDENT, ''])
                if not (flags & 0x01):
                    cur = [None, IDENT, '']
                if flags & 0x02:
                    cur[0] = struct.unpack_from('<H', b, p)[0]
                    p += 2
                if flags & 0x04:
                    cur[1], p = matrix(b, p)
                if flags & 0x08:  # colour transform with alpha
                    r = Bits(b, p)
                    ha, hm, n = r.u(1), r.u(1), r.u(4)
                    r.pos += n * ((4 if hm else 0) + (4 if ha else 0))
                    p = r.end()
                if flags & 0x10:
                    p += 2
                if flags & 0x20:
                    cur[2], p = cstr(b, p)
                disp[depth] = cur
            elif code == 28:
                disp.pop(struct.unpack_from('<H', b, data)[0], None)
            elif code == 5:
                disp.pop(struct.unpack_from('<H', b, data + 2)[0], None)
        if frames == 0:
            account()
        return per, frames


def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    m = Movie(args[0])
    x0, y0, x1, y1 = (v / 20 for v in m.stage)
    W, H = x1 - x0, y1 - y0
    per, frames = m.timeline(m.root_at, len(m.b))
    print(f'{os.path.basename(args[0])}: stage {W:.0f}x{H:.0f}, {frames} root frames')
    total = None
    for d in sorted(per):
        names, box, ids = per[d]
        bx = tuple(v / 20 for v in box)
        cl = (max(bx[0], x0), max(bx[1], y0), min(bx[2], x1), min(bx[3], y1))
        if cl[2] <= cl[0] or cl[3] <= cl[1]:
            continue
        total = union(total, cl)
        nm = ','.join(sorted(names)) or '-'
        print(f'  depth {d:4} {nm[:40]:40} px {cl[0]:6.0f},{cl[1]:5.0f} - {cl[2]:6.0f},{cl[3]:5.0f}   '
              f'frac {(cl[0]-x0)/W:.3f},{(cl[1]-y0)/H:.3f} - {(cl[2]-x0)/W:.3f},{(cl[3]-y0)/H:.3f}')
    if total:
        print(f'  all        px {total[0]:.0f},{total[1]:.0f} - {total[2]:.0f},{total[3]:.0f}   frac '
              f'{(total[0]-x0)/W:.3f},{(total[1]-y0)/H:.3f} - {(total[2]-x0)/W:.3f},{(total[3]-y0)/H:.3f}')


if __name__ == '__main__':
    main()
