"""Print an XEX2 header's facts: title/media ID, version, region, ratings, libraries, imports.
xex_info.py <default.xex>"""
import struct, sys

d = open(sys.argv[1], 'rb').read()
assert d[:4] == b'XEX2', 'not XEX2'
mod_flags, pe_off, _, sec_off, nopt = struct.unpack_from('>IIIII', d, 4)
print(f"module flags {mod_flags:08X}, PE data at 0x{pe_off:X}, security info 0x{sec_off:X}")
opts = {}
for i in range(nopt):
    k, v = struct.unpack_from('>II', d, 0x18 + 8 * i)
    opts[k] = v
names = {0x000002FF: 'resources', 0x000003FF: 'file format', 0x00010001: 'base address',
         0x00010100: 'entry point', 0x00010201: 'image base', 0x000103FF: 'import libraries',
         0x00018002: 'checksum/timestamp', 0x000183FF: 'original PE name', 0x000200FF: 'static libraries',
         0x00020104: 'TLS', 0x00020200: 'default stack size', 0x00020301: 'fs cache size',
         0x00020401: 'heap size', 0x00030000: 'system flags', 0x00040006: 'execution info',
         0x00040310: 'game ratings', 0x00040404: 'LAN key', 0x000405FF: 'Xbox 360 logo',
         0x000406FF: 'multidisc media IDs', 0x000407FF: 'alternate title IDs', 0x00040801: 'additional title memory',
         0x00E10402: 'exports by name'}
for k, v in opts.items():
    print(f"  opt {k:08X} {names.get(k, '?'):22} = {v:08X}")
if 0x00040006 in opts:
    o = opts[0x00040006]
    media, ver, base_ver, title, plat, exe_type, disc, ndisc, savegame = struct.unpack_from('>IIIIBBBBI', d, o)
    def v(x): return f"{x >> 28}.{(x >> 24) & 15}.{(x >> 8) & 0xFFFF}.{x & 0xFF}"
    print(f"title ID {title:08X}  media ID {media:08X}  version {v(ver)}  base version {v(base_ver)}  "
          f"disc {disc}/{ndisc}  savegame ID {savegame:08X}")
if 0x000183FF in opts:
    o = opts[0x000183FF]; n = struct.unpack_from('>I', d, o)[0]
    print('original PE name:', d[o + 4:o + n].split(b'\0')[0].decode())
if 0x000200FF in opts:
    o = opts[0x000200FF]; n = struct.unpack_from('>I', d, o)[0]
    libs = []
    for p in range(o + 4, o + n, 16):
        name = d[p:p + 8].split(b'\0')[0].decode()
        a, b, c, e = struct.unpack_from('>HHHH', d, p + 8)
        libs.append(f"{name} {a}.{b}.{c}.{e & 0x7FFF}")
    print('static libraries:', ', '.join(libs))
# Region and allowed media live in the security info
img_size = struct.unpack_from('>I', d, sec_off + 4)[0]
region = struct.unpack_from('>I', d, sec_off + 0x178)[0]
media_flags = struct.unpack_from('>I', d, sec_off + 0x17C)[0]
print(f"image size {img_size:08X}  game regions {region:08X}  allowed media {media_flags:08X}")
if 0x00040310 in opts:
    print('ratings bytes:', d[opts[0x00040310]:opts[0x00040310] + 12].hex())
if 0x000103FF in opts:
    o = opts[0x000103FF]
    size, strsz, nlib = struct.unpack_from('>III', d, o)
    strs = d[o + 12:o + 12 + strsz].split(b'\0')
    strs = [s.decode() for s in strs if s]
    p = o + 12 + strsz
    for i in range(nlib):
        lsz = struct.unpack_from('>I', d, p)[0]
        ver, minver = struct.unpack_from('>II', d, p + 0x24 - 8 + 8) if False else (0, 0)
        nidx, ncount = struct.unpack_from('>HH', d, p + 0x24 - 4 + 4)
        vv = struct.unpack_from('>I', d, p + 0x1C)[0]
        print(f"import lib {strs[nidx] if nidx < len(strs) else nidx}  version {vv >> 28}.{(vv >> 24) & 15}.{(vv >> 8) & 0xFFFF}.{vv & 0xFF}  records {ncount}")
        p += lsz
