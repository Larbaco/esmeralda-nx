"""A disposable Repel fixture from a replay's GBA save: 3 REPELs in the bag
and 2 steps left on a Repel in effect (VAR_REPEL_STEP_COUNT).

  repel-save.py IN.sav OUT.sav
"""
from pathlib import Path
import runpy
import struct
import sys

layout = runpy.run_path(str(Path(__file__).resolve().parents[2] / "tools/save-facts.py"))
Slot, valid_slots = layout["Slot"], layout["valid_slots"]
BAG_ITEMS, BAG_ITEMS_COUNT = 0x560, 30   # SaveBlock1.bagPocket_Items
VARS = 0x139C                # SaveBlock1.vars
VAR_REPEL_STEP_COUNT = 0x4021
ITEM_REPEL = 86

image = bytearray(Path(sys.argv[1]).read_bytes())
slots = valid_slots(image)
assert slots
for _, slot in slots:
    s = Slot(image, slot)
    bag = [struct.unpack_from("<HH", image, s.at(BAG_ITEMS + 4 * i)) for i in range(BAG_ITEMS_COUNT)]
    index = next(i for i, (item, _) in enumerate(bag) if item in (ITEM_REPEL, 0))
    for offset, value in ((BAG_ITEMS + 4 * index, ITEM_REPEL), (BAG_ITEMS + 4 * index + 2, 3 ^ s.key),
                          (VARS + 2 * (VAR_REPEL_STEP_COUNT - 0x4000), 2)):
        struct.pack_into("<H", image, s.at(offset), value)
    s.done()
with open(sys.argv[2], "xb") as fixture:
    fixture.write(image)
