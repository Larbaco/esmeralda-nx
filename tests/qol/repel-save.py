"""A disposable Repel fixture from a replay's GBA save: 3 REPELs in the bag
and 2 steps left on a Repel in effect (VAR_REPEL_STEP_COUNT).

  repel-save.py IN.sav OUT.sav
"""
from pathlib import Path
import runpy
import struct
import sys

layout = runpy.run_path(str(Path(__file__).resolve().parents[2] / "tools/save-facts.py"))
SECTOR, DATA, SIZES = layout["SECTOR"], layout["DATA"], layout["SIZES"]
ENCRYPTION_KEY = 0xAC        # SaveBlock2.encryptionKey
BAG_ITEMS, BAG_ITEMS_COUNT = 0x560, 30   # SaveBlock1.bagPocket_Items
VARS = 0x139C                # SaveBlock1.vars
VAR_REPEL_STEP_COUNT = 0x4021
ITEM_REPEL = 86

image = bytearray(Path(sys.argv[1]).read_bytes())
changed = 0
for slot in range(2):
    blocks, _ = layout["read_slot"](image, slot)
    if blocks is None:
        continue
    starts = {}
    for i in range(layout["SECTORS_PER_SLOT"]):
        start = (slot * layout["SECTORS_PER_SLOT"] + i) * SECTOR
        starts[struct.unpack_from("<H", image, start + 0xFF4)[0]] = start
    key = struct.unpack_from("<I", image, starts[0] + ENCRYPTION_KEY)[0] & 0xFFFF

    def sb1(offset):
        block, rest = divmod(offset, DATA)
        return block + 1, starts[block + 1] + rest

    bag = [struct.unpack_from("<HH", image, sb1(BAG_ITEMS + 4 * i)[1]) for i in range(BAG_ITEMS_COUNT)]
    index = next(i for i, (item, _) in enumerate(bag) if item in (ITEM_REPEL, 0))
    touched = set()
    for offset, value in ((BAG_ITEMS + 4 * index, ITEM_REPEL), (BAG_ITEMS + 4 * index + 2, 3 ^ key),
                          (VARS + 2 * (VAR_REPEL_STEP_COUNT - 0x4000), 2)):
        sid, at = sb1(offset)
        struct.pack_into("<H", image, at, value)
        touched.add(sid)
    for sid in touched:
        struct.pack_into("<H", image, starts[sid] + 0xFF6, layout["checksum"](image[starts[sid]:starts[sid] + SIZES[sid]]))
    assert layout["read_slot"](image, slot)[0] is not None
    changed += 1
assert changed
with open(sys.argv[2], "xb") as fixture:
    fixture.write(image)
