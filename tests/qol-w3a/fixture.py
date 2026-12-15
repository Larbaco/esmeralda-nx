"""A disposable QoL W3 fixture from a replay's GBA save: items added to the
bag, flags set, the registered item, a party Pokemon's HP.

  fixture.py IN.sav OUT.sav [--item NAME:COUNT]... [--flag NAME|0xN]...
                            [--register NAME] [--hp SLOT:HP]

NAME is pret's constant without its prefix (HM03, OLD_ROD, BADGE05_GET).
Each item goes to its pocket's first empty slot, or tops up the slot that
holds it. Both save slots are edited, so either one loads.
"""
from pathlib import Path
import argparse
import re
import runpy
import struct

ROOT = Path(__file__).resolve().parents[2]
layout = runpy.run_path(str(ROOT / "tools/save-facts.py"))
SECTOR, DATA, SIZES = layout["SECTOR"], layout["DATA"], layout["SIZES"]
PRET = ROOT / "third_party/pokeemerald"
ENCRYPTION_KEY = 0xAC  # SaveBlock2.encryptionKey
REGISTERED_ITEM = 0x496
FLAGS = 0x1270
PARTY, MON_SIZE, MON_HP = 0x238, 100, 86
# SaveBlock1 pockets: offset, slots; the pocket each item ID range goes to.
POCKETS = {"items": (0x560, 30), "key": (0x5D8, 30), "balls": (0x650, 16), "tmhm": (0x690, 64), "berries": (0x790, 46)}


def constants(header, prefix):
    found = {}
    for name, value in re.findall(rf"#define {prefix}(\w+)\s+(\w+)", (PRET / header).read_text()):
        if value.isdigit():
            found[name] = int(value)
        elif value.startswith("0x"):
            found[name] = int(value, 16)
        elif value.startswith(prefix) and value[len(prefix):] in found:
            found[name] = found[value[len(prefix):]]
    return found


ITEMS = constants("include/constants/items.h", "ITEM_")
FLAG_NUMBERS = {"BADGE%02d_GET" % n: 0x866 + n for n in range(1, 9)}


def pocket(item):
    if ITEMS["MASTER_BALL"] <= item <= ITEMS["PREMIER_BALL"]:
        return "balls"
    if ITEMS["TM01"] <= item <= ITEMS["HM08"]:
        return "tmhm"
    if ITEMS["CHERI_BERRY"] <= item <= ITEMS["ENIGMA_BERRY"]:
        return "berries"
    if ITEMS["MACH_BIKE"] <= item <= ITEMS["MAGMA_EMBLEM"] or item == ITEMS["OLD_SEA_MAP"]:
        return "key"
    return "items"


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("src")
    parser.add_argument("dst")
    parser.add_argument("--item", action="append", default=[])
    parser.add_argument("--flag", action="append", default=[])
    parser.add_argument("--register")
    parser.add_argument("--hp", action="append", default=[])
    args = parser.parse_args()

    items = [(ITEMS[name], int(count)) for name, count in (i.split(":") for i in args.item)]
    flags = [int(f, 0) if f.startswith("0x") else FLAG_NUMBERS[f] for f in args.flag]
    image = bytearray(Path(args.src).read_bytes())
    changed = 0
    for slot in range(2):
        if layout["read_slot"](image, slot)[0] is None:
            continue
        starts = {}
        for i in range(layout["SECTORS_PER_SLOT"]):
            start = (slot * layout["SECTORS_PER_SLOT"] + i) * SECTOR
            starts[struct.unpack_from("<H", image, start + 0xFF4)[0]] = start
        key = struct.unpack_from("<I", image, starts[0] + ENCRYPTION_KEY)[0] & 0xFFFF
        touched = set()

        def at(offset):
            block, rest = divmod(offset, DATA)
            touched.add(block + 1)
            return starts[block + 1] + rest

        for item, count in items:
            base, size = POCKETS[pocket(item)]
            bag = [struct.unpack_from("<HH", image, at(base + 4 * i)) for i in range(size)]
            index = next(i for i, (held, _) in enumerate(bag) if held in (item, 0))
            total = count + (bag[index][1] ^ key if bag[index][0] == item else 0)
            struct.pack_into("<HH", image, at(base + 4 * index), item, total ^ key)
        for flag in flags:
            image[at(FLAGS + flag // 8)] |= 1 << (flag % 8)
        if args.register:
            struct.pack_into("<H", image, at(REGISTERED_ITEM), ITEMS[args.register])
        for entry in args.hp:
            mon, hp = (int(x) for x in entry.split(":"))
            struct.pack_into("<H", image, at(PARTY + MON_SIZE * mon + MON_HP), hp)
        for sid in touched:
            struct.pack_into("<H", image, starts[sid] + 0xFF6,
                             layout["checksum"](image[starts[sid]:starts[sid] + SIZES[sid]]))
        assert layout["read_slot"](image, slot)[0] is not None
        changed += 1
    assert changed
    with open(args.dst, "xb") as fixture:
        fixture.write(image)


main()
