"""Print each ASF/WMV movie's video codec, size, audio format and duration: asf_info.py <file>..."""
import struct, sys, uuid
STREAM = uuid.UUID('B7DC0791-A9B7-11CF-8EE6-00C00C205365').bytes_le
FILEP = uuid.UUID('8CABDCA1-A947-11CF-8EE4-00C00C205365').bytes_le
VIDEO = uuid.UUID('BC19EFC0-5B4D-11CF-A8FD-00805F5C442B').bytes_le
AUDIO = uuid.UUID('F8699E40-5B4D-11CF-A8FD-00805F5C442B').bytes_le
EXTSTREAM = uuid.UUID('14E6A5CB-C672-4332-8399-A96952065B5A').bytes_le
HDREXT = uuid.UUID('5FBF03B5-A92E-11CF-8EE3-00C00C205365').bytes_le
for path in sys.argv[1:]:
    d = open(path, 'rb').read(1 << 16)
    hsize = struct.unpack_from('<Q', d, 16)[0]; n = struct.unpack_from('<I', d, 24)[0]
    o = 30; out = []; dur = None; fps = []
    def walk(o, end):
        global dur
        while o + 24 <= end:
            g = d[o:o + 16]; sz = struct.unpack_from('<Q', d, o + 16)[0]
            if sz < 24: break
            if g == FILEP:
                play = struct.unpack_from('<Q', d, o + 24 + 40)[0]; pre = struct.unpack_from('<Q', d, o + 24 + 56)[0]
                dur = play / 1e7 - pre / 1000
            elif g == STREAM:
                t = d[o + 24:o + 40]; tsd = struct.unpack_from('<I', d, o + 24 + 40)[0]
                p = o + 24 + 54
                if t == VIDEO:
                    w, h = struct.unpack_from('<II', d, p)
                    fourcc = d[p + 11 + 16:p + 11 + 20].decode('latin1')
                    out.append(f"video {fourcc} {w}x{h}")
                elif t == AUDIO:
                    tag, ch, rate, bps = struct.unpack_from('<HHII', d, p)
                    out.append(f"audio tag 0x{tag:04X} {ch}ch {rate}Hz {bps * 8 // 1000}kbps")
            elif g == EXTSTREAM:
                avg = struct.unpack_from('<Q', d, o + 24 + 56)[0]
                if avg: fps.append(round(1e7 / avg, 3))
            elif g == HDREXT:
                walk(o + 24 + 22, o + sz)
            o += sz
    walk(30, min(hsize, len(d)))
    print(f"{path.split('/')[-1]:14} {dur and round(dur, 1)}s fps={fps} " + '; '.join(out))
