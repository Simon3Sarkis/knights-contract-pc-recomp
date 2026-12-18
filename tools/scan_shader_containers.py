"""Count Xbox 360 shader containers (magic 0x102A1100 pixel, 0x102A1101 vertex, big-endian) in game files.

Usage: python tools/scan_shader_containers.py <game dir> [--list]
Prints per-extension counts of files holding raw (uncompressed) containers, and how many files of each
extension hold none (those may be compressed). Reads only; writes nothing.
"""
import os, sys, collections
root = sys.argv[1]
MAG = (b'\x10\x2a\x11\x00', b'\x10\x2a\x11\x01')
by_ext = collections.defaultdict(lambda: [0, 0, 0, 0])  # files with, files without, pixel, vertex
for dp, dn, fn in os.walk(root):
    for f in fn:
        p = os.path.join(dp, f)
        ext = os.path.splitext(f)[1].lower() or '(none)'
        try:
            d = open(p, 'rb').read()
        except OSError:
            continue
        px = d.count(MAG[0]); vx = d.count(MAG[1])
        e = by_ext[ext]
        if px or vx:
            e[0] += 1; e[2] += px; e[3] += vx
            if '--list' in sys.argv: print(f'{px:6d} {vx:6d}  {os.path.relpath(p, root)}')
        else:
            e[1] += 1
for ext, (w, wo, px, vx) in sorted(by_ext.items(), key=lambda x: -(x[1][2] + x[1][3])):
    print(f'{ext:10s} files with {w:5d}  without {wo:5d}  pixel {px:7d}  vertex {vx:7d}')
