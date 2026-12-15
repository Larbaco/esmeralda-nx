#!/usr/bin/env python3
"""Write platform/dist/rom_assets.tsv: where each INCBIN'd file is in the ROM.

    tools/dist/gen-rom-table.py PRET ROM [OUT]

PRET is a pret build copy whose assets are built (build/dev/pret after a
build). Every file an INCBIN_*, INCGFX_* or .incbin in its sources names
(tools/dist/incbin.py) is looked up in the ROM, which must be the
USA ROM (sha1 in third_party/pokeemerald/rom.sha1). The table holds, per
file, its ROM offset, size and SHA-1: facts about the ROM, never its bytes.

A file whose bytes are found more than once (a palette two screens share,
a file two sites name) is listed at its lowest offset: the bytes there are
the file's bytes, so every occurrence is the same copy. A file whose bytes
are not in the ROM fails the run, so the table always covers the build,
except the port's own files listed in own_assets.txt beside the table.
"""

import hashlib
import os
import sys
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from incbin import load_own_assets, site_files  # noqa: E402
from romfonts import original_asset, width_assets  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
DEFAULT_OUT = os.path.join(ROOT, "platform", "dist", "rom_assets.tsv")


def main(argv):
    if len(argv) not in (3, 4):
        sys.stderr.write(__doc__)
        return 2
    pret, rom_path = argv[1], argv[2]
    out = argv[3] if len(argv) == 4 else DEFAULT_OUT
    with open(rom_path, "rb") as f:
        rom = f.read()
    with open(os.path.join(ROOT, "third_party", "pokeemerald", "rom.sha1")) as f:
        want = f.read().split()[0]
    rom_sha1 = hashlib.sha1(rom).hexdigest()
    if rom_sha1 != want:
        sys.stderr.write("gen-rom-table: %s has sha1 %s, not the USA ROM's %s\n" % (rom_path, rom_sha1, want))
        return 1

    own = load_own_assets(os.path.join(os.path.dirname(os.path.abspath(out)), "own_assets.txt"))
    widths = width_assets(Path(pret, "src/fonts.c").read_text())
    paths = sorted(({path for _, path in site_files(pret)} - own) | widths.keys())
    rows, missing, repeated = [], [], 0
    for path in paths:
        data = widths.get(path) or original_asset(path, Path(pret, path).read_bytes())
        if not data:
            missing.append(path + " (empty)")
            continue
        offset = rom.find(data)
        if offset < 0:
            missing.append(path)
            continue
        if rom.find(data, offset + 1) >= 0:
            repeated += 1
        rows.append((path, offset, len(data), hashlib.sha1(data).hexdigest()))
    if missing:
        sys.stderr.write("gen-rom-table: %d file(s) not found in the ROM:\n" % len(missing))
        for path in missing:
            sys.stderr.write("  %s\n" % path)
        return 1

    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    with open(out, "w", encoding="utf-8") as f:
        f.write("# Where each INCBIN'd asset file is in Pokemon Emerald (USA), sha1 %s.\n" % rom_sha1)
        f.write("# Offsets, sizes and hashes only: no ROM bytes. tools/dist/gen-rom-table.py writes it;\n")
        f.write("# a file found more than once is listed at its lowest offset.\n")
        f.write("# path\trom_offset\tsize\tsha1\n")
        for path, offset, size, sha1 in rows:
            f.write("%s\t%#08x\t%d\t%s\n" % (path, offset, size, sha1))
    total = sum(r[2] for r in rows)
    print("gen-rom-table: %d files, %d bytes, %d found more than once -> %s" % (len(rows), total, repeated, out))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
