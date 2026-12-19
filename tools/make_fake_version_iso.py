"""Tests only: a tiny disc image holding the player's Default.xex with another version number.

The setup window must refuse another version of Knights Contract before anything is copied. We have
no other version, so this makes one: the game's own Default.xex (from the player's extracted game,
never shipped) with the version in its execution info changed, in a minimal XDVDFS image (sector 32
volume descriptor at offset 0, one root entry "default.xex"). The output stays under work/.

    python tools/make_fake_version_iso.py <game>/Default.xex work/fake_version.iso
"""

import struct
import sys

SECTOR = 2048


def main() -> None:
    xex = bytearray(open(sys.argv[1], "rb").read())
    assert xex[:4] == b"XEX2", "not an XEX2"
    count = struct.unpack_from(">I", xex, 0x14)[0]
    for i in range(count):
        key, value = struct.unpack_from(">II", xex, 0x18 + i * 8)
        if key == 0x00040006:  # execution info: media id, version, base version, title id, ...
            old = struct.unpack_from(">I", xex, value + 4)[0]
            struct.pack_into(">I", xex, value + 4, old + 0x100)  # a later build number
            print(f"version {old:08X} -> {old + 0x100:08X}")
            break
    else:
        raise SystemExit("no execution info")

    name = b"default.xex"
    image = bytearray(34 * SECTOR)
    vd = 32 * SECTOR
    image[vd:vd + 20] = b"MICROSOFT*XBOX*MEDIA"
    struct.pack_into("<II", image, vd + 20, 33, SECTOR)  # root directory sector, size
    image[vd + 2028:vd + 2048] = b"MICROSOFT*XBOX*MEDIA"
    root = 33 * SECTOR
    image[root:root + SECTOR] = b"\xff" * SECTOR
    entry = struct.pack("<HHIIBB", 0, 0, 34, len(xex), 0x80, len(name)) + name
    image[root:root + len(entry)] = entry
    image += xex
    image += b"\0" * (-len(image) % SECTOR)
    open(sys.argv[2], "wb").write(image)
    print(f"{sys.argv[2]}: {len(image)} bytes")


if __name__ == "__main__":
    main()
