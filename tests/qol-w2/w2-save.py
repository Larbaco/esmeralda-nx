"""A disposable QoL W2 fixture from the menus replay's GBA save: the party's
first Pokemon (in the newest save slot, the one the game loads) becomes an ONIX that knows STRENGTH, TACKLE, HARDEN and BIND,
the second a KADABRA, each with the EXP of its level; the ITEMS pocket starts with a METAL COAT and a RARE
CANDY, and the TM pocket holds TM06.

  w2-save.py IN.sav OUT.sav
"""
from pathlib import Path
import re
import runpy
import struct
import sys

ROOT = Path(__file__).resolve().parents[2]
layout = runpy.run_path(str(ROOT / "tools/save-facts.py"))
SECTOR, DATA, SIZES = layout["SECTOR"], layout["DATA"], layout["SIZES"]
ENCRYPTION_KEY = 0xAC                     # SaveBlock2.encryptionKey
PARTY, MON_SIZE = 0x238, 100              # SaveBlock1.playerParty
BAG_ITEMS, BAG_ITEMS_COUNT = 0x560, 30    # SaveBlock1.bagPocket_Items
BAG_TMHM = 0x690                          # SaveBlock1.bagPocket_TMHM
PRET = ROOT / "third_party/pokeemerald/include/constants"


def constants(header, prefix):
    text = (PRET / header).read_text()
    return {m[0]: int(m[1], 0) for m in re.findall(r"#define (%s\w+)\s+(\d+|0x[0-9A-Fa-f]+)\b" % prefix, text)}


SPECIES = constants("species.h", "SPECIES_")
MOVES = constants("moves.h", "MOVE_")
ITEMS = constants("items.h", "ITEM_")
# BoxPokemon substructs by personality % 24: Growth, Attacks, EVs, Misc.
ORDERS = ["GAEM", "GAME", "GEAM", "GEMA", "GMAE", "GMEA", "AGEM", "AGME", "AEGM", "AEMG", "AMGE", "AMEG",
          "EGAM", "EGMA", "EAGM", "EAMG", "EMGA", "EMAG", "MGAE", "MGEA", "MAGE", "MAEG", "MEGA", "MEAG"]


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
    struct.pack_into("<H", secure, growth, SPECIES["SPECIES_" + species])
    struct.pack_into("<I", secure, growth + 4, GROWTH[species](mon[84]))
    for i, move in enumerate(moves + ("NONE",) * (4 - len(moves))):
        struct.pack_into("<H", secure, attacks + 2 * i, MOVES["MOVE_" + move])
        secure[attacks + 8 + i] = 5 if move != "NONE" else 0
    mon[8:18] = encode(species)
    struct.pack_into("<H", mon, 28, sum(struct.unpack("<24H", secure)) & 0xFFFF)
    for i in range(12):
        struct.pack_into("<I", mon, 32 + 4 * i, struct.unpack_from("<I", secure, 4 * i)[0] ^ key)


image = bytearray(Path(sys.argv[1]).read_bytes())
newest = max(layout["read_slot"](image, slot)[1] or 0 for slot in range(2))
changed = 0
for slot in range(2):
    blocks, counter = layout["read_slot"](image, slot)
    if blocks is None or counter != newest:
        continue
    starts = {}
    for i in range(layout["SECTORS_PER_SLOT"]):
        start = (slot * layout["SECTORS_PER_SLOT"] + i) * SECTOR
        starts[struct.unpack_from("<H", image, start + 0xFF4)[0]] = start
    key = struct.unpack_from("<I", image, starts[0] + ENCRYPTION_KEY)[0] & 0xFFFF
    sb1 = starts[1]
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
    pocket = [(ITEMS["ITEM_METAL_COAT"], 1 ^ key), (ITEMS["ITEM_RARE_CANDY"], 1 ^ key)] + pocket[:BAG_ITEMS_COUNT - 2]
    assert pocket[-1][0] == 0 and pocket[-2][0] == 0
    for i, entry in enumerate(pocket):
        struct.pack_into("<HH", image, at + 4 * i, *entry)
    assert struct.unpack_from("<H", image, sb1 + BAG_TMHM)[0] == 0
    struct.pack_into("<HH", image, sb1 + BAG_TMHM, ITEMS["ITEM_TM06"], 1 ^ key)

    struct.pack_into("<H", image, sb1 + 0xFF6, layout["checksum"](image[sb1:sb1 + SIZES[1]]))
    assert layout["read_slot"](image, slot)[0] is not None
    changed += 1
assert changed
with open(sys.argv[2], "xb") as fixture:
    fixture.write(image)
