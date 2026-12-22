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
import runpy
import struct

ROOT = Path(__file__).resolve().parents[2]
layout = runpy.run_path(str(ROOT / "tools/save-facts.py"))
Slot, valid_slots = layout["Slot"], layout["valid_slots"]
sf = runpy.run_path(str(ROOT / "tools/save-fixture.py"))  # pret's constants and tables
C, POCKETS = sf["C"], sf["POCKETS"]
REGISTERED_ITEM = 0x496
FLAGS = 0x1270
PARTY, MON_SIZE, MON_HP = 0x238, 100, 86


def pocket(item):
    """The bag pocket (a key of POCKETS) an item ID goes to."""
    if C("ITEM_MASTER_BALL") <= item <= C("ITEM_PREMIER_BALL"):
        return 2
    if C("ITEM_TM01") <= item <= C("ITEM_HM08"):
        return 3
    if C("ITEM_CHERI_BERRY") <= item <= C("ITEM_ENIGMA_BERRY"):
        return 4
    if C("ITEM_MACH_BIKE") <= item <= C("ITEM_MAGMA_EMBLEM") or item == C("ITEM_OLD_SEA_MAP"):
        return 5
    return 1


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("src")
    parser.add_argument("dst")
    parser.add_argument("--item", action="append", default=[])
    parser.add_argument("--flag", action="append", default=[])
    parser.add_argument("--register")
    parser.add_argument("--hp", action="append", default=[])
    args = parser.parse_args()

    items = [(C("ITEM_" + name), int(count)) for name, count in (i.split(":") for i in args.item)]
    flags = [int(f, 0) if f.startswith("0x") else C("FLAG_" + f) for f in args.flag]
    image = bytearray(Path(args.src).read_bytes())
    slots = valid_slots(image)
    assert slots
    for _, slot in slots:
        s = Slot(image, slot)
        at, key = s.at, s.key
        for item, count in items:
            base, size = POCKETS[pocket(item)]
            bag = [struct.unpack_from("<HH", image, at(base + 4 * i)) for i in range(size)]
            index = next(i for i, (held, _) in enumerate(bag) if held in (item, 0))
            total = count + (bag[index][1] ^ key if bag[index][0] == item else 0)
            struct.pack_into("<HH", image, at(base + 4 * index), item, total ^ key)
        for flag in flags:
            image[at(FLAGS + flag // 8)] |= 1 << (flag % 8)
        if args.register:
            struct.pack_into("<H", image, at(REGISTERED_ITEM), C("ITEM_" + args.register))
        for entry in args.hp:
            mon, hp = (int(x) for x in entry.split(":"))
            struct.pack_into("<H", image, at(PARTY + MON_SIZE * mon + MON_HP), hp)
        s.done()
    with open(args.dst, "xb") as fixture:
        fixture.write(image)


main()
