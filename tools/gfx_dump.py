"""Dump a Scaleform movie (.gfx: GFX/CFX = SWF/compressed SWF): tags, sprites and ActionScript 2.

    python tools/gfx_dump.py game/finalizedXbox360/FS/ui/menu/menu_titlemenu.gfx [--actions]

For planning edits to the game's menus (PC SETTINGS, EXIT GAME). Reads only; prints to stdout.
"""
import struct
import sys
import zlib

TAGS = {0: 'End', 1: 'ShowFrame', 2: 'DefineShape', 4: 'PlaceObject', 5: 'RemoveObject', 6: 'DefineBits',
        9: 'SetBackgroundColor', 10: 'DefineFont', 11: 'DefineText', 12: 'DoAction', 13: 'DefineFontInfo',
        22: 'DefineShape2', 26: 'PlaceObject2', 28: 'RemoveObject2', 32: 'DefineShape3', 33: 'DefineText2',
        34: 'DefineButton2', 36: 'DefineBitsLossless2', 37: 'DefineEditText', 39: 'DefineSprite', 43: 'FrameLabel',
        46: 'DefineMorphShape', 48: 'DefineFont2', 56: 'ExportAssets', 57: 'ImportAssets', 59: 'DoInitAction',
        62: 'DefineFontInfo2', 69: 'FileAttributes', 70: 'PlaceObject3', 71: 'ImportAssets2', 73: 'DefineFontAlignZones',
        74: 'CSMTextSettings', 75: 'DefineFont3', 77: 'Metadata', 78: 'DefineScalingGrid', 83: 'DefineShape4',
        84: 'DefineMorphShape2', 86: 'DefineSceneAndFrameLabelData', 88: 'DefineFontName',
        1000: 'GFX_ExporterInfo', 1001: 'GFX_DefineExternalImage', 1002: 'GFX_FontTextureInfo',
        1003: 'GFX_DefineExternalGradient', 1004: 'GFX_DefineGradientMap', 1005: 'GFX_DefineCompactedFont',
        1006: 'GFX_DefineExternalSound', 1007: 'GFX_DefineExternalStreamSound', 1008: 'GFX_DefineSubImage',
        1009: 'GFX_DefineExternalImage2'}

ACTIONS = {0x04: 'NextFrame', 0x05: 'PrevFrame', 0x06: 'Play', 0x07: 'Stop', 0x0A: 'Add', 0x0B: 'Subtract',
           0x0C: 'Multiply', 0x0D: 'Divide', 0x0E: 'Equals', 0x0F: 'Less', 0x10: 'And', 0x11: 'Or', 0x12: 'Not',
           0x13: 'StringEquals', 0x14: 'StringLength', 0x17: 'Pop', 0x18: 'ToInteger', 0x1C: 'GetVariable',
           0x1D: 'SetVariable', 0x20: 'SetTarget2', 0x21: 'StringAdd', 0x22: 'GetProperty', 0x23: 'SetProperty',
           0x24: 'CloneSprite', 0x25: 'RemoveSprite', 0x26: 'Trace', 0x27: 'StartDrag', 0x28: 'EndDrag',
           0x34: 'GetTime', 0x3A: 'Delete', 0x3B: 'Delete2', 0x3C: 'DefineLocal', 0x3D: 'CallFunction',
           0x3E: 'Return', 0x3F: 'Modulo', 0x40: 'NewObject', 0x41: 'DefineLocal2', 0x42: 'InitArray',
           0x43: 'InitObject', 0x44: 'TypeOf', 0x45: 'TargetPath', 0x46: 'Enumerate', 0x47: 'Add2', 0x48: 'Less2',
           0x49: 'Equals2', 0x4A: 'ToNumber', 0x4B: 'ToString', 0x4C: 'PushDuplicate', 0x4D: 'StackSwap',
           0x4E: 'GetMember', 0x4F: 'SetMember', 0x50: 'Increment', 0x51: 'Decrement', 0x52: 'CallMethod',
           0x53: 'NewMethod', 0x54: 'InstanceOf', 0x55: 'Enumerate2', 0x60: 'BitAnd', 0x61: 'BitOr', 0x62: 'BitXor',
           0x63: 'BitLShift', 0x64: 'BitRShift', 0x65: 'BitURShift', 0x66: 'StrictEquals', 0x67: 'Greater',
           0x68: 'StringGreater', 0x69: 'Extends', 0x81: 'GotoFrame', 0x83: 'GetURL', 0x87: 'StoreRegister',
           0x88: 'ConstantPool', 0x8A: 'WaitForFrame', 0x8B: 'SetTarget', 0x8C: 'GoToLabel', 0x8E: 'DefineFunction2',
           0x8F: 'Try', 0x94: 'With', 0x96: 'Push', 0x99: 'Jump', 0x9A: 'GetURL2', 0x9B: 'DefineFunction',
           0x9D: 'If', 0x9E: 'Call', 0x9F: 'GotoFrame2'}


def load(path):
    d = open(path, 'rb').read()
    sig = d[:3]
    if sig in (b'CFX', b'CWS'):
        body = zlib.decompress(d[8:])
    elif sig in (b'GFX', b'FWS'):
        body = d[8:]
    else:
        raise SystemExit(f'not a movie: {sig!r}')
    return d[:8], body


def rect_len(b, at):
    nbits = b[at] >> 3
    return (5 + 4 * nbits + 7) // 8


def tags(b, at, end):
    while at < end:
        code_len = struct.unpack_from('<H', b, at)[0]
        code, ln = code_len >> 6, code_len & 0x3f
        hdr = 2
        if ln == 0x3f:
            ln = struct.unpack_from('<I', b, at + 2)[0]
            hdr = 6
        yield code, at, at + hdr, ln
        at += hdr + ln
        if code == 0:
            break


def cstr(b, at):
    e = b.index(b'\0', at)
    return b[at:e].decode('latin-1'), e + 1


def actions(b, at, end, pool=None, indent='      '):
    pool = pool if pool is not None else []
    while at < end:
        op = b[at]
        if op == 0:
            print(f'{indent}{at:06x} End')
            return
        ln = struct.unpack_from('<H', b, at + 1)[0] if op >= 0x80 else 0
        data = b[at + 3:at + 3 + ln]
        name = ACTIONS.get(op, f'op{op:02x}')
        arg = ''
        if op == 0x88:
            n = struct.unpack_from('<H', data, 0)[0]
            p, pool[:] = 2, []
            for _ in range(n):
                s, p = cstr(data, p)
                pool.append(s)
            arg = f'{n} strings'
        elif op == 0x96:
            vals, p = [], 0
            while p < len(data):
                t = data[p]; p += 1
                if t == 0:
                    s, p = cstr(data, p); vals.append(repr(s))
                elif t == 1:
                    vals.append(str(struct.unpack_from('<f', data, p)[0])); p += 4
                elif t == 2:
                    vals.append('null')
                elif t == 3:
                    vals.append('undefined')
                elif t == 4:
                    vals.append(f'r{data[p]}'); p += 1
                elif t == 5:
                    vals.append(str(bool(data[p]))); p += 1
                elif t == 6:
                    dd = data[p:p + 8]; vals.append(str(struct.unpack('<d', dd[4:] + dd[:4])[0])); p += 8
                elif t == 7:
                    vals.append(str(struct.unpack_from('<i', data, p)[0])); p += 4
                elif t == 8:
                    i = data[p]; vals.append(repr(pool[i]) if i < len(pool) else f'c{i}'); p += 1
                elif t == 9:
                    i = struct.unpack_from('<H', data, p)[0]
                    vals.append(repr(pool[i]) if i < len(pool) else f'c{i}'); p += 2
                else:
                    vals.append(f'?{t}'); break
            arg = ', '.join(vals)
        elif op in (0x99, 0x9D):
            off = struct.unpack_from('<h', data, 0)[0]
            arg = f'-> {at + 3 + ln + off:06x}'
        elif op == 0x8C:
            arg = repr(cstr(data, 0)[0])
        elif op == 0x81:
            arg = str(struct.unpack_from('<H', data, 0)[0])
        elif op == 0x9B:
            fn, p = cstr(data, 0)
            n = struct.unpack_from('<H', data, p)[0]; p += 2
            params = []
            for _ in range(n):
                s, p = cstr(data, p); params.append(s)
            size = struct.unpack_from('<H', data, p)[0]
            arg = f'{fn}({", ".join(params)}) body {size} bytes'
        elif op == 0x8E:
            fn, p = cstr(data, 0)
            n = struct.unpack_from('<H', data, p)[0]; p += 2
            p += 3  # register count, flags
            params = []
            for _ in range(n):
                r = data[p]; s, p = cstr(data, p + 1); params.append(f'{s}@r{r}' if r else s)
            size = struct.unpack_from('<H', data, p)[0]
            arg = f'{fn}({", ".join(params)}) body {size} bytes'
        elif op == 0x87:
            arg = f'r{data[0]}'
        print(f'{indent}{at:06x} {name} {arg}')
        at += 3 + ln if op >= 0x80 else 1


def dump(b, at, end, show_actions, depth=0):
    pad = '  ' * depth
    frame = 0
    for code, start, data, ln in tags(b, at, end):
        name = TAGS.get(code, f'tag{code}')
        info = ''
        if code == 39:
            sid, frames = struct.unpack_from('<HH', b, data)
            print(f'{pad}{start:06x} DefineSprite id {sid} frames {frames}')
            dump(b, data + 4, data + ln, show_actions, depth + 1)
            continue
        if code == 1:
            frame += 1
            info = f'-> frame {frame}'
        elif code == 43:
            info = repr(cstr(b, data)[0])
        elif code in (26, 70):
            flags = b[data]
            p = data + 1 + (1 if code == 70 else 0)
            depth_ = struct.unpack_from('<H', b, p)[0]; p += 2
            cid = None
            if code == 70 and b[data + 1] & 0x08:  # class name
                _, p = cstr(b, p)
            if flags & 0x02:
                cid = struct.unpack_from('<H', b, p)[0]; p += 2
            nm = ''
            if flags & 0x20:
                q = p
                if flags & 0x04:  # matrix: skip
                    q += 0  # names follow matrix/cxform; locate by search instead
                # find the name: last zero-terminated printable run before the tag end
                seg = b[p:data + ln]
                parts = [s for s in seg.split(b'\0') if s and all(32 <= c < 127 for c in s)]
                nm = parts[0].decode() if parts else '?'
            info = f'depth {depth_}' + (f' char {cid}' if cid is not None else ' (move)') + (f' name {nm}' if nm else '')
        elif code == 37:
            cid = struct.unpack_from('<H', b, data)[0]
            seg = b[data + 2:data + ln]
            parts = [s.decode('latin-1') for s in seg.split(b'\0') if len(s) > 1 and all(32 <= c < 127 for c in s)]
            info = f'id {cid} {parts[:2]}'
        elif code == 56:
            n = struct.unpack_from('<H', b, data)[0]; p = data + 2; ex = []
            for _ in range(n):
                cid = struct.unpack_from('<H', b, p)[0]; s, p = cstr(b, p + 2); ex.append(f'{cid}={s}')
            info = ' '.join(ex)
        elif code == 57 or code == 71:
            url, p = cstr(b, data)
            info = url
        elif code in (2, 22, 32, 83, 1001, 1008, 1009, 34, 10, 48, 75, 1005, 11, 33):
            info = f'id {struct.unpack_from("<H", b, data)[0]}'
        elif code == 59:
            info = f'sprite {struct.unpack_from("<H", b, data)[0]}'
        print(f'{pad}{start:06x} {name} {ln} {info}')
        if show_actions and code == 12:
            actions(b, data, data + ln, indent=pad + '      ')
        if show_actions and code == 59:
            actions(b, data + 2, data + ln, indent=pad + '      ')


def main():
    header, b = load(sys.argv[1])
    show = '--actions' in sys.argv
    at = rect_len(b, 0)
    rate, count = struct.unpack_from('<HH', b, at)
    print(f'{header[:3].decode()} v{header[3]} size {len(b) + 8} frames {count} rate {rate / 256}')
    dump(b, at + 4, len(b), show)


if __name__ == '__main__':
    main()
