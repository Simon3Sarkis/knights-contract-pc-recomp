"""Generate src/kc_shader_prep.inc: what the game needs to build its shaders before the first frame.

The port keeps a shader cache (cache/shaders/shareable: 4E4D0821.xsh = guest shaders,
4E4D0821.<fbo|fsi>.vk.xpso = pipeline descriptions). At start the SDK builds every stored pipeline.
A new player starts with an empty cache, so each shader and pipeline would be built the first time a
scene shows it. This tool reads the caches of test and play sessions and writes a recipe the port
follows at start (src/kc_shader_prep.cpp):

- each shader: where its microcode is in the player's own game (the program image, a loose .fxb
  effect file, or an effect inside a zlib stream of a file such as FS/ShaderPack.pak), the few words
  the game rewrites at run time (vertex fetch instructions, set from each model's vertex layout), and
  the hash the rebuilt microcode must have;
- each pipeline description whose shaders can all be rebuilt (render states and shader hashes).

No game files or microcode go into the output: the port reads them from the player's copy and checks
each rebuilt shader against its hash. Same design as Forza 3's tools/make_shader_prep.py.

Usage: python tools/make_shader_prep.py <game dir> <image> <cache dir>...
  <game dir>  the extracted game (game/), searched for .fxb files and for zlib streams in every
              .pak and .knl file
  <image>     the program image, guest 0x82000000 (work/xexdump/Default_82000000_*.bin)
  <cache dir> folders searched for 4E4D0821.xsh / 4E4D0821.*.vk.xpso
Add --made <file> (a dump from a run with --kc_dump_created_shaders=<file>) to cover the shaders the game
compiles itself (Scaleform, the movie player): matched by type and size against the cached shaders
not found in any file, they become PrepMade entries (hash at creation -> hash drawn + patches); the port
saves them in the player's cache when the game creates them, for the next start.
Every shader in the game's files is listed: those seen in the caches first (kPrepUsedShaderCount), then
the rest, which the port adds only with kc_prepare_all_shaders (for the SDK's offline pipeline libraries;
pipelines still come only from the caches).
"""
import glob
import os
import re
import struct
import sys
import zlib

import numpy as np
import xxhash

NOP_EXPORT = (0xC8000000, 0x00000000, 0x02000000)  # an output write the draw replaced (unused interpolator)


def draw_time_rewrite(created, drawn):
    """Whether two same-size vertex shaders differ only the way the game's draws rewrite one: within
    3-word instructions that are vertex fetches in both (same fetch constant; format, stride and
    destination may change), an output write replaced by NOP_EXPORT (an interpolator the pixel shader
    doesn't read) or moved to another interpolator slot. Measured 2026-12-18: the game-compiled vertex shaders drawn in coldoff2 differ from
    their creation form in 8-16 of 27-39 words, all of these two kinds (NOTES 18)."""
    if len(created) % 3:
        return False
    for i in range(0, len(created), 3):
        a, b = tuple(int(x) for x in created[i:i + 3]), tuple(int(x) for x in drawn[i:i + 3])
        if a == b or b == NOP_EXPORT:
            continue
        # vertex fetch in both, same fetch constant (bits 20-24)
        if a[0] & 0x1F == 0 and b[0] & 0x1F == 0 and (a[0] >> 20) & 0x1F == (b[0] >> 20) & 0x1F:
            continue
        # an output write moved to another interpolator slot (export register, low byte of word 0)
        if (a[0] ^ b[0]) & ~0xFF == 0 and a[1:] == b[1:] and a[0] >> 24 == 0xC8:
            continue
        return False
    return True


TITLE = '4E4D0821'
IMAGE_BASE = 0x82000000
PIPELINE_RECORD = 68  # PipelineStoredDescription: description hash (8) + PipelineDescription (60)
MAX_PATCHED_FRACTION = 0.25  # more rewritten words than this: not the same shader
# Files whose zlib streams can hold effects (FS/ShaderPack.pak, the character and stage packages, the
# .knl file): every .pak and .knl of the game.
ZLIB_GLOBS = ['**/*.pak', '**/*.knl']


def containers(d):
    """Xbox 360 shader containers in a blob: (byte offset of microcode, type 0 vertex / 1 pixel, words)."""
    out = []
    for m in re.finditer(rb'\x10\x2a\x11[\x00\x01]', d):
        c = m.start()
        if c + 28 > len(d):
            continue
        flags, vsize, psize, _, _, _, so = struct.unpack('>7I', d[c:c + 28])
        if not (0x24 <= so < vsize < 0x100000) or c + vsize + psize > len(d) or c + so + 8 > len(d):
            continue
        po, size = struct.unpack('>2I', d[c + so:c + so + 8])
        if size == 0 or size % 4 or po + size > psize:
            continue
        o = c + vsize + po
        # 0x102A1101 = vertex, 0x102A1100 = pixel; the cache stores 0 = vertex, 1 = pixel.
        out.append((o, 0 if flags & 1 else 1, d[o:o + size]))
    return out


def zlib_streams(d):
    """(offset, compressed size, inflated bytes) of every zlib stream that holds a shader container."""
    out = []
    for m in re.finditer(rb'\x78[\x01\x5e\x9c\xda]', d):
        o = m.start()
        try:
            zlib.decompressobj().decompress(d[o:o + 64])  # most false starts fail here, fast
        except zlib.error:
            continue
        z = zlib.decompressobj()
        try:
            u = z.decompress(d[o:o + 0x400000])
        except zlib.error:
            continue
        if not z.eof or b'\x10\x2a\x11' not in u:
            continue
        csize = min(len(d) - o, 0x400000) - len(z.unused_data)
        out.append((o, csize, u))
    return out


def main():
    made_path = None
    if '--made' in sys.argv:
        made_path = sys.argv[sys.argv.index('--made') + 1]
    args = [a for a in sys.argv[1:] if not a.startswith('--') and a != made_path]
    if len(args) < 3:
        sys.exit(__doc__)
    game, image_path, cache_dirs = args[0], args[1], args[2:]
    list_all = True

    # Shaders and pipelines from every cache.
    shaders, xsh_header = {}, None
    pipelines, xpso_headers = {'fbo': {}, 'fsi': {}}, {}
    for src in cache_dirs:
        for path in glob.glob(os.path.join(src, '**', f'{TITLE}.xsh'), recursive=True):
            d = open(path, 'rb').read()
            if d[:4] != b'XESH':
                continue
            if xsh_header is None:
                xsh_header = d[:8]
            elif d[:8] != xsh_header:
                print(f'skipped {path}: other shader storage version')
                continue
            q = 8
            while q + 12 <= len(d):
                h, w = struct.unpack('<QI', d[q:q + 12])
                n = w & 0x7FFFFFFF
                if q + 12 + n * 4 > len(d):
                    break
                shaders[h] = (w >> 31, d[q + 12:q + 12 + n * 4])
                q += 12 + n * 4
        for path in glob.glob(os.path.join(src, '**', f'{TITLE}.*.vk.xpso'), recursive=True):
            name = os.path.basename(path)
            if name.count('.') != 3:
                continue  # other draw resolution scales keep their own files (4E4D0821.scaleNxN...)
            kind = 'fsi' if '.fsi.' in name else 'fbo'
            d = open(path, 'rb').read()
            if d[:4] != b'XEPS':
                continue
            header = xpso_headers.setdefault(kind, d[:12])
            if d[:12] != header:
                print(f'skipped {path}: other pipeline storage version')
                continue
            for i in range(12, len(d) - PIPELINE_RECORD + 1, PIPELINE_RECORD):
                record = d[i:i + PIPELINE_RECORD]
                pipelines[kind][record[:8]] = record

    # Where shaders are. source = (kind, game path, offset, compressed size, inflated size):
    # kind 0 image, 1 loose file, 3 zlib stream in a file.
    sources = [(0, '', 0, 0, 0)]
    blobs = [open(image_path, 'rb').read()]
    for p in sorted(glob.glob(os.path.join(game, '**', '*.fxb'), recursive=True)):
        sources.append((1, os.path.relpath(p, game).replace('\\', '/'), 0, 0, 0))
        blobs.append(open(p, 'rb').read())
    zlib_files = sorted({os.path.relpath(p, game).replace('\\', '/')
                         for g in ZLIB_GLOBS for p in glob.glob(os.path.join(game, g), recursive=True)})
    for rel in zlib_files:
        d = open(os.path.join(game, rel), 'rb').read()
        for o, csize, u in zlib_streams(d):
            sources.append((3, rel, o, csize, len(u)))
            blobs.append(u)
    by_shape = {}  # (type, dwords) -> [(source, byte offset, words)]
    every = {}  # hash -> (type, source, offset, words): every shader in the files, unpatched
    for si, d in enumerate(blobs):
        for o, t, u in containers(d):
            by_shape.setdefault((t, len(u) // 4), []).append((si, o, u))
            every.setdefault(xxhash.xxh3_64_intdigest(u), (t, si, o, u))
    print(f'{len(blobs) - 1} effect blobs, {len(every)} distinct shaders in the files')

    # Candidate locations of each cached shader (fewest rewritten words first).
    candidates = {}
    for h, (t, ucode) in shaders.items():
        want = np.frombuffer(ucode, dtype='>u4')
        n = len(want)
        best, found = None, []
        for si, o, u in by_shape.get((t, n), []):
            diff = np.nonzero(np.frombuffer(u, dtype='>u4') != want)[0]
            if len(diff) > MAX_PATCHED_FRACTION * n:
                continue
            if best is None or len(diff) < best:
                best, found = len(diff), []
            if len(diff) == best:
                found.append((si, o, [(int(i), int(want[i])) for i in diff]))
        if found:
            candidates[h] = found

    # Read as few blobs as possible: the image, then loose files, then the streams covering most.
    chosen = {}
    for h, found in candidates.items():
        pick = min(found, key=lambda f: (sources[f[0]][0], f[0]))
        if sources[pick[0]][0] < 3:
            chosen[h] = pick
    left = {h: f for h, f in candidates.items() if h not in chosen}
    while left:
        cover = {}
        for h, found in left.items():
            for f in found:
                cover.setdefault(f[0], set()).add(h)
        si = max(cover, key=lambda s: (len(cover[s]), -s))
        for h in cover[si]:
            chosen[h] = next(f for f in left[h] if f[0] == si)
            del left[h]

    recipes = {}
    for h, (si, o, patches) in chosen.items():
        t, ucode = shaders[h]
        n = len(ucode) // 4
        rebuilt = bytearray(blobs[si][o:o + n * 4])
        for i, v in patches:
            rebuilt[i * 4:i * 4 + 4] = struct.pack('>I', v)
        assert xxhash.xxh3_64_intdigest(bytes(rebuilt)) == h
        recipes[h] = (t, si, o, n, patches)
    # Raw microcode in the program image, outside any container: D3D's own built-in shaders (2 vertex
    # shaders used in play, at 0x82000770 and 0x82000CD0; found 2026-12-18, NOTES 18).
    for h, (t, ucode) in shaders.items():
        if h in recipes:
            continue
        o = blobs[0].find(ucode)
        while o >= 0 and o % 4:
            o = blobs[0].find(ucode, o + 1)
        if o >= 0:
            recipes[h] = (t, 0, o, len(ucode) // 4, [])
    seen = len(recipes)
    if list_all:
        for h, (t, si, o, u) in every.items():
            if h not in recipes:
                recipes[h] = (t, si, o, len(u) // 4, [])

    # Shaders the game compiles itself: their microcode at creation (dump) -> the form drawn.
    made = {}
    if made_path:
        d = open(made_path, 'rb').read()
        created = {}
        q = 8
        while q + 12 <= len(d):
            h, w = struct.unpack('<QI', d[q:q + 12])
            n = w & 0x7FFFFFFF
            created[h] = (w >> 31, d[q + 12:q + 12 + n * 4])
            q += 12 + n * 4
        for h, (t, ucode) in shaders.items():
            if h in recipes:
                continue
            want = np.frombuffer(ucode, dtype='>u4')
            best = None
            for ch, (ct, cu) in created.items():
                if ct != t or len(cu) != len(ucode):
                    continue
                have = np.frombuffer(cu, dtype='>u4')
                diff = np.nonzero(have != want)[0]
                if len(diff) > MAX_PATCHED_FRACTION * len(want) and not draw_time_rewrite(have, want):
                    continue
                if best is None or len(diff) < len(best[1]):
                    best = (ch, diff)
            if best:
                ch, diff = best
                made[h] = (ch, t, len(want), [(int(i), int(want[i])) for i in diff])
        print(f'{len(made)} of {len(shaders) - len(recipes)} shaders not in the files are made by the game '
              f'({len(created)} created shaders in the dump)')

    out_pipelines = {}
    for kind, records in pipelines.items():
        kept = []
        for record in records.values():
            vs, _, ps, _ = struct.unpack('<QQQQ', record[8:40])
            if (vs in recipes or vs in made) and (ps == 0 or ps in recipes or ps in made):
                kept.append(record)
        out_pipelines[kind] = sorted(kept)

    used = sorted({r[1] for r in recipes.values()})
    index = {si: i for i, si in enumerate(used)}

    def game_path(rel):
        return 'game:\\\\' + rel.replace('/', '\\\\')

    lines = [
        '// Generated by tools/make_shader_prep.py: do not edit. No game data: shader hashes, where each',
        '// shader is in the game, the words the game rewrites at run time, and pipeline descriptions',
        '// (render states). See src/kc_shader_prep.cpp.',
        f'// {len(recipes)} shaders ({seen} of {len(shaders)} cached ones found, {len(made)} made by the game), '
        + ', '.join(f'{k} {len(v)} of {len(pipelines[k])} pipelines' for k, v in out_pipelines.items())
        + f', {len(used)} sources',
        '',
        f'constexpr uint32_t kPrepImageBase = 0x{IMAGE_BASE:08X};',
        'constexpr PrepSource kPrepSources[] = {',
    ]
    for si in used:
        kind, path, off, csize, usize = sources[si]
        lines.append(f'    {{{kind}, "{game_path(path) if path else ""}", {off}, {csize}, {usize}}},')
    lines += ['};', '']
    patch_list = []
    lines.append('constexpr PrepShader kPrepShaders[] = {')
    ordered = sorted(recipes.items(), key=lambda kv: (kv[0] not in shaders, kv[0]))
    for h, (t, si, o, n, patches) in ordered:
        lines.append(f'    {{0x{h:016X}ull, {t}, {index[si]}, {o}, {n}, {len(patch_list)}, {len(patches)}}},')
        patch_list += patches
    lines += ['};', f'constexpr size_t kPrepUsedShaderCount = {seen};', '', 'constexpr PrepMade kPrepMade[] = {']
    for h, (ch, t, n, patches) in sorted(made.items()):
        lines.append(f'    {{0x{ch:016X}ull, 0x{h:016X}ull, {t}, {n}, {len(patch_list)}, {len(patches)}}},')
        patch_list += patches
    if not made:
        lines.append('    {0, 0, 0, 0, 0, 0},')
    lines += ['};', '', 'constexpr PrepPatch kPrepPatches[] = {']
    for i in range(0, len(patch_list), 6):
        lines.append('    ' + ' '.join(f'{{{w}, 0x{v:08X}}},' for w, v in patch_list[i:i + 6]))
    if not patch_list:
        lines.append('    {0, 0},')
    lines += ['};', '']

    def byte_array(name, data):
        lines.append(f'constexpr uint8_t {name}[] = {{')
        for i in range(0, len(data), 20):
            lines.append('    ' + ' '.join(f'0x{b:02X},' for b in data[i:i + 20]))
        lines.append('};')

    byte_array('kPrepXshHeader', xsh_header)
    for kind in ('fbo', 'fsi'):
        cap = kind.capitalize()
        byte_array(f'kPrepXpsoHeader{cap}', xpso_headers.get(kind, b'XEPS' + b'\0' * 8))
        byte_array(f'kPrepPipelines{cap}', b''.join(out_pipelines[kind]) or b'\0')
        lines.append(f'constexpr size_t kPrepPipelineCount{cap} = {len(out_pipelines[kind])};')
    out = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'src', 'kc_shader_prep.inc')
    with open(out, 'w', newline='\n') as f:
        f.write('\n'.join(lines) + '\n')
    print(lines[3])
    missing = [h for h in shaders if h not in recipes and h not in made]
    print(f'{len(missing)} cached shaders not found in the game files (made by the game while running):',
          ' '.join(f'{h:016X}/{"vp"[shaders[h][0]]}{len(shaders[h][1]) // 4}' for h in missing[:30]))


if __name__ == '__main__':
    main()
