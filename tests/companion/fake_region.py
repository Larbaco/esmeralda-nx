#!/usr/bin/env python3
"""A made-up /api/region answer (docs/COMPANION.md, "The Hoenn map") for the page's tests: the same layout the console serves, with tiles
the tests draw themselves (a sea, a land, a coast and a check) in place of the game's picture, so that nothing of the game's art is
in the repo. 87 sections, the first sixteen the towns' places at the same cells as the game's, so a snapshot's marks land on them.

  fake_region.py OUT.bin      writes it (16,400 bytes, as long as the real one)
"""
import struct
import sys

TILES_W, TILES_H, OX, OY, COLS, ROWS, FIRST, COLORS, NTILES, NSEC = 32, 20, 1, 2, 28, 15, 112, 32, 233, 87

# the first sixteen sections of the game's list sit at these grid cells (x, y, w, h): the towns and cities of Hoenn
SECTIONS = [(4, 11, 1, 1), (4, 9, 1, 1), (2, 14, 1, 1), (5, 3, 1, 1), (3, 0, 1, 1), (4, 6, 1, 1), (17, 10, 1, 1), (1, 9, 1, 1),
            (8, 10, 1, 2), (8, 6, 2, 1), (0, 5, 1, 2), (12, 0, 1, 1), (18, 3, 2, 1), (24, 5, 2, 1), (21, 7, 1, 1), (27, 8, 1, 2)]


# the Battle Frontier and the Southern Island, sections 58 and 73 of the game's list (the marks that need a landmark flag)
LANDMARKS = {58: (22, 12, 1, 1), 73: (12, 14, 1, 1)}


def make():
    out = bytearray(b"HRM1")
    out += bytes([TILES_W, TILES_H, OX, OY, COLS, ROWS, FIRST, COLORS])
    out += struct.pack("<HH", NTILES, NSEC)
    palette = [(0x1F, 0x1F, 0x1F)] * COLORS
    palette[0] = (0x10, 0x18, 0x1F)   # sea
    palette[1] = (0x0A, 0x1C, 0x0C)   # land
    palette[2] = (0x1A, 0x1A, 0x14)   # coast
    palette[3] = (0x1F, 0x1F, 0x1F)
    for r, g, b in palette:
        out += struct.pack("<H", r | g << 5 | b << 10)
    tiles = bytearray(NTILES * 64)
    for y in range(8):
        for x in range(8):
            tiles[0 * 64 + y * 8 + x] = FIRST + 0
            tiles[1 * 64 + y * 8 + x] = FIRST + 1
            tiles[2 * 64 + y * 8 + x] = FIRST + (2 if (x + y) % 2 == 0 else 1)
            tiles[3 * 64 + y * 8 + x] = FIRST + (3 if (x // 4 + y // 4) % 2 == 0 else 0)
    out += tiles
    tilemap = bytearray()
    for ty in range(TILES_H):
        for tx in range(TILES_W):
            inside = 1 <= tx < 29 and 2 <= ty < 17
            tilemap.append(1 if inside and (tx + ty) % 7 else 2 if inside else 0)
    out += tilemap
    grid = bytearray([255] * (COLS * ROWS))
    for i, (x, y, w, h) in list(enumerate(SECTIONS)) + [(i, r) for i, r in LANDMARKS.items()]:
        for dy in range(h):
            for dx in range(w):
                grid[(y + dy) * COLS + x + dx] = i
    out += grid
    for i in range(NSEC):
        out += bytes(SECTIONS[i] if i < len(SECTIONS) else LANDMARKS.get(i, (0, 0, 1, 1)))
    return bytes(out)


if __name__ == "__main__":
    data = make()
    assert len(data) == 16 + COLORS * 2 + NTILES * 64 + TILES_W * TILES_H + COLS * ROWS + 4 * NSEC == 16400
    if len(sys.argv) == 2:
        open(sys.argv[1], "wb").write(data)
        print(f"wrote {sys.argv[1]} ({len(data)} bytes)")
    else:
        sys.exit(__doc__)
