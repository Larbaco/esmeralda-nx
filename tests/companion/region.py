#!/usr/bin/env python3
"""GET /api/region's payload (companion_state_region, platform/companion_state.c, docs/COMPANION.md, "The Hoenn map"), against pret's own
pipeline.

  region.py gdb OUT_DIR           prints a gdb script that calls companion_state_region on the host build and dumps the answer to
                                  OUT_DIR/region.bin (its size to stdout as "REGION N")
  region.py check OUT_DIR PRET    compares the dump with what pret's own tools make of the same files: gbagfx's 8-bit tiles of
                                  graphics/pokenav/region_map/map.png, its palette, the tile map map.bin, the section grid of
                                  src/data/region_map/region_map_layout.h and the rectangles of region_map_sections.json

The answer is the layout of docs/COMPANION.md, "The Hoenn map": "HRM1", the sizes, the palette, 233 tiles of 64 bytes, the 32 x 20 tile
map, the 28 x 15 grid of section ids and the rectangle of every section. Nothing is taken from the game's answer but the
answer itself. Prints one line per mismatch and exits 1 if there is any.
"""
import json
import re
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

TILES_W, TILES_H, COLS, ROWS, NTILES, COLORS, FIRST = 32, 20, 28, 15, 233, 32, 112


def gdb(out):
    print("\n".join(["set pagination off", "set confirm off", "break companion_frame", "run",
                     "set $pp = (unsigned char **)malloc(8)", "set $n = (unsigned long)companion_state_region($pp)",
                     'printf "REGION %lu\\n", $n', f"dump binary memory {out}/region.bin *$pp (*$pp + $n)",
                     "set $m = (unsigned long)companion_state_region($pp)", 'printf "AGAIN %lu\\n", $m', "kill", "quit"]))


def convert(gbagfx, src, kind, *flags):
    with tempfile.TemporaryDirectory(dir=Path(src).parents[3]) as tmp:
        out = Path(tmp) / f"x.{kind}"
        subprocess.run([gbagfx, str(src), str(out), *flags], check=True, capture_output=True)
        return out.read_bytes()


def mapsec_ids(pret):
    return {s["id"]: i for i, s in enumerate(json.loads((pret / "src/data/region_map/region_map_sections.json").read_text())["map_sections"])}


def check(out, pret):
    out, pret, errors = Path(out), Path(pret), []
    gbagfx = str(pret / "tools/gbagfx/gbagfx")
    blob = (out / "region.bin").read_bytes()
    said = re.search(r"^REGION (\d+)$", (out / "region.out").read_text(), re.M)
    again = re.search(r"^AGAIN (\d+)$", (out / "region.out").read_text(), re.M)
    if said is None or int(said.group(1)) != len(blob) or again is None or again.group(1) != said.group(1):
        errors.append(f"the size answered: {said and said.group(1)} then {again and again.group(1)}, the dump holds {len(blob)}")
    ids = mapsec_ids(pret)
    sections = json.loads((pret / "src/data/region_map/region_map_sections.json").read_text())["map_sections"]
    if blob[:4] != b"HRM1" or tuple(blob[4:12]) != (TILES_W, TILES_H, 1, 2, COLS, ROWS, FIRST, COLORS):
        errors.append(f"header {blob[:12]!r}")
    ntiles, nsec_said = struct.unpack_from("<HH", blob, 12)
    if ntiles != NTILES:
        errors.append(f"{ntiles} tiles, want {NTILES}")
    at = 16
    pal = blob[at:at + COLORS * 2]
    at += COLORS * 2
    want_pal = convert(gbagfx, pret / "graphics/pokenav/region_map/map.pal", "gbapal")
    if pal != want_pal[:COLORS * 2]:
        errors.append("the palette differs from gbagfx's .gbapal of map.pal")
    tiles = blob[at:at + NTILES * 64]
    at += NTILES * 64
    want_tiles = convert(gbagfx, pret / "graphics/pokenav/region_map/map.png", "8bpp", "-num_tiles", str(NTILES), "-Wnum_tiles")
    if tiles != want_tiles[:NTILES * 64] or len(want_tiles) < NTILES * 64:
        errors.append(f"the {NTILES} tiles differ from gbagfx's 8bpp of map.png ({len(want_tiles)} bytes)")
    tilemap = blob[at:at + TILES_W * TILES_H]
    at += TILES_W * TILES_H
    raw_map = (pret / "graphics/pokenav/region_map/map.bin").read_bytes()
    want_map = b"".join(raw_map[y * 64:y * 64 + TILES_W] for y in range(TILES_H))
    if tilemap != want_map or len(raw_map) != 4096:
        errors.append(f"the tile map differs from map.bin's top left {TILES_W} x {TILES_H} ({len(raw_map)} bytes)")
    grid = blob[at:at + COLS * ROWS]
    at += COLS * ROWS
    text = (pret / "src/data/region_map/region_map_layout.h").read_text()
    names = re.findall(r"MAPSEC_\w+", text[text.index("{"):])
    consts = (pret / "include/constants/region_map_sections.h")
    if not consts.exists():  # the patched build copy has the generated header; the submodule's tree has the template only
        consts = pret / "../../include/constants/region_map_sections.h"
    numbers = {n: i for i, n in enumerate(re.findall(r"^\s*(MAPSEC_\w+),", consts.read_text(), re.M))}
    want_grid = bytes(numbers[n] for n in names)
    if len(want_grid) != COLS * ROWS or grid != want_grid:
        errors.append(f"the {COLS} x {ROWS} grid of section ids differs from region_map_layout.h's ({len(want_grid)} entries)")
    secs = blob[at:]
    want_secs = b"".join(bytes([s.get("x", 0), s.get("y", 0), s.get("width", 1), s.get("height", 1)]) for s in sections)  # the template's defaults
    hoenn = ids["MAPSEC_DYNAMIC"]  # the sections before the dynamic ones and Kanto's
    if nsec_said != hoenn or secs != want_secs[:4 * hoenn]:
        errors.append(f"the {nsec_said} section rectangles differ from region_map_sections.json's first {hoenn}")
    if len(blob) != at + 4 * nsec_said:
        errors.append(f"{len(blob)} bytes, want {at + 4 * nsec_said}")
    for e in errors:
        print(e)
    print(("FAIL" if errors else "ok") + f": the answer ({len(blob)} bytes) against gbagfx's tiles and palette, map.bin, the grid and "
          f"{nsec_said} section rectangles of pret, {len(errors)} mismatches")
    return 1 if errors else 0


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "gdb":
        gdb(sys.argv[2])
    elif len(sys.argv) == 4 and sys.argv[1] == "check":
        sys.exit(check(sys.argv[2], sys.argv[3]))
    else:
        sys.exit(__doc__)
