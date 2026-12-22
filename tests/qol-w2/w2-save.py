"""A disposable QoL W2 fixture from the menus replay's GBA save: the party's
first Pokemon (in the newest save slot, the one the game loads) becomes an ONIX that knows STRENGTH, TACKLE, HARDEN and BIND,
the second a KADABRA, each with the EXP of its level; the ITEMS pocket starts with a METAL COAT and a RARE
CANDY, and the TM pocket holds TM06.

  w2-save.py IN.sav OUT.sav
"""
from pathlib import Path
import runpy
import struct
import sys

ROOT = Path(__file__).resolve().parents[2]
layout = runpy.run_path(str(ROOT / "tools/save-facts.py"))
DATA, Slot, valid_slots = layout["DATA"], layout["Slot"], layout["valid_slots"]
sf = runpy.run_path(str(ROOT / "tools/save-fixture.py"))  # pret's constants and tables
C, ORDERS = sf["C"], sf["SUBSTRUCT_ORDERS"]
PARTY, MON_SIZE = 0x238, 100              # SaveBlock1.playerParty
BAG_ITEMS, BAG_ITEMS_COUNT = 0x560, 30    # SaveBlock1.bagPocket_Items
BAG_TMHM = 0x690                          # SaveBlock1.bagPocket_TMHM


def encode(name):
    return bytes(0xBB + ord(c) - ord("A") for c in name) + b"\xff" * (10 - len(name))


# The EXP at the start of a level, by growth rate (gExperienceTables).
GROWTH = {"ONIX": lambda n: n ** 3, "KADABRA": lambda n: 6 * n ** 3 // 5 - 15 * n ** 2 + 100 * n - 140}


def remake(mon, species, moves):
    personality, ot_id = struct.unpack_from("<II", mon, 0)
    key = personality ^ ot_id
    secure = bytearray(48)
    for i in range(12):
        struct.pack_into("<I", secure, 4 * i, struct.unpack_from("<I", mon, 32 + 4 * i)[0] ^ key)
    order = ORDERS[personality % 24]
    growth, attacks = 12 * order.index("G"), 12 * order.index("A")
    struct.pack_into("<H", secure, growth, C("SPECIES_" + species))
    struct.pack_into("<I", secure, growth + 4, GROWTH[species](mon[84]))
    for i, move in enumerate(moves + ("NONE",) * (4 - len(moves))):
        struct.pack_into("<H", secure, attacks + 2 * i, C("MOVE_" + move))
        secure[attacks + 8 + i] = 5 if move != "NONE" else 0
    mon[8:18] = encode(species)
    struct.pack_into("<H", mon, 28, sum(struct.unpack("<24H", secure)) & 0xFFFF)
    for i in range(12):
        struct.pack_into("<I", mon, 32 + 4 * i, struct.unpack_from("<I", secure, 4 * i)[0] ^ key)


image = bytearray(Path(sys.argv[1]).read_bytes())
slots = valid_slots(image)
assert slots
for _, slot in [s for s in slots if s[0] == max(slots)[0]]:
    s = Slot(image, slot)
    sb1 = s.sector(1, 0)  # SaveBlock1 starts the sector after SaveBlock2
    assert PARTY + 2 * MON_SIZE <= DATA and BAG_TMHM + 4 <= DATA
    assert image[sb1 + 0x234] >= 2

    for index, (species, moves) in enumerate((("ONIX", ("STRENGTH", "TACKLE", "HARDEN", "BIND")),
                                              ("KADABRA", ("TELEPORT", "KINESIS", "CONFUSION")))):
        at = sb1 + PARTY + index * MON_SIZE
        mon = bytearray(image[at:at + MON_SIZE])
        remake(mon, species, moves)
        image[at:at + MON_SIZE] = mon

    at = sb1 + BAG_ITEMS
    pocket = [struct.unpack_from("<HH", image, at + 4 * i) for i in range(BAG_ITEMS_COUNT)]
    pocket = [(C("ITEM_METAL_COAT"), 1 ^ s.key), (C("ITEM_RARE_CANDY"), 1 ^ s.key)] + pocket[:BAG_ITEMS_COUNT - 2]
    assert pocket[-1][0] == 0 and pocket[-2][0] == 0
    for i, entry in enumerate(pocket):
        struct.pack_into("<HH", image, at + 4 * i, *entry)
    assert struct.unpack_from("<H", image, sb1 + BAG_TMHM)[0] == 0
    struct.pack_into("<HH", image, sb1 + BAG_TMHM, C("ITEM_TM06"), 1 ^ s.key)

    s.done()
with open(sys.argv[2], "xb") as fixture:
    fixture.write(image)
