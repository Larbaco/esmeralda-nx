"""D4's table against the ROM and a from-ROM build (docs/DISTRIBUTION.md, D4).

    ESMERALDA_ROM=... python3 -I tests/dist/tables.py BUILD_DIR...

Every row of platform/dist/rom_tables.tsv names ROM bytes with its SHA-1, and
in each build the original bytes of every range it zeroed (OBJ.romtables)
are the ROM's at the row's offset: the boot copy restores them exactly.
"""
import hashlib
import os
import sys
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/dist"))
import romtables  # noqa: E402

rom = Path(os.environ["ESMERALDA_ROM"]).read_bytes()
assert hashlib.sha1(rom).hexdigest() == (ROOT / "third_party/pokeemerald/rom.sha1").read_text().split()[0]
rows = [r for v in romtables.load().values() for r in v]
bad = [r for r in rows if hashlib.sha1(rom[r[3]:r[3] + r[2]]).hexdigest() != r[4]]
assert not bad, f"rows whose ROM bytes differ: {bad[:5]}"
print(f"tables: {len(rows)} rows, {sum(r[2] for r in rows)} bytes, all equal to the ROM")
for build in sys.argv[1:]:
    blobs = [b for p in sorted(Path(build).rglob("*.romtables")) for b in romtables.read_blobs(p)]
    wrong = [hex(offset) for offset, data in blobs if rom[offset:offset + len(data)] != data]
    assert not wrong, f"{build}: zeroed bytes differ from the ROM at {wrong[:5]}"
    applied = Counter((offset, len(data)) for offset, data in blobs)
    expected = Counter((r[3], r[2]) for r in rows)
    print(f"tables: {build}: {len(blobs)} ranges zeroed, each the ROM's bytes; "
          f"{'every row' if applied == expected else 'NOT every row'} applied")
    assert applied == expected
