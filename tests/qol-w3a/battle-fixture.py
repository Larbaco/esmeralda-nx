"""Battle fixtures for tests/qol-w3a/battle.sh, made from a GBA save (the
output of fixture.py or the menus replay's):

  battle-fixture.py IN.sav OUT.sav [--button-mode normal|lr|l=a] [--full-storage]

--button-mode  SaveBlock2's optionsButtonMode (OPTION's BUTTON MODE).
--full-storage the party to 6 and every one of the PC's 420 slots holding a
               copy of party slot 1, so IsPlayerPartyAndPokemonStorageFull()
               is true.
Both save slots are edited, so either one loads.
"""
from pathlib import Path
import argparse
import runpy
import struct

ROOT = Path(__file__).resolve().parents[2]
layout = runpy.run_path(str(ROOT / "tools/save-facts.py"))
SECTOR, DATA, SIZES = layout["SECTOR"], layout["DATA"], layout["SIZES"]
SECTORS_PER_SLOT = layout["SECTORS_PER_SLOT"]
BUTTON_MODE = 0x13  # SaveBlock2.optionsButtonMode
PARTY_COUNT, PARTY, MON_SIZE, BOX_MON_SIZE = 0x234, 0x238, 100, 80  # SaveBlock1
SB1_FIRST_SECTION, STORAGE_FIRST_SECTION = 1, 5
BOX_SLOTS = 14 * 30
MODES = {"normal": 0, "lr": 1, "l=a": 2}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("src")
    parser.add_argument("dst")
    parser.add_argument("--button-mode", choices=sorted(MODES))
    parser.add_argument("--full-storage", action="store_true")
    args = parser.parse_args()

    image = bytearray(Path(args.src).read_bytes())
    for slot in range(2):
        if layout["read_slot"](image, slot)[0] is None:
            continue
        starts = {}
        for i in range(SECTORS_PER_SLOT):
            start = (slot * SECTORS_PER_SLOT + i) * SECTOR
            starts[struct.unpack_from("<H", image, start + 0xFF4)[0]] = start
        touched = set()

        def at(section, offset):
            touched.add(section)
            return starts[section] + offset

        def at_block(first_section, offset):
            section, rest = divmod(offset, DATA)
            return at(first_section + section, rest)

        if args.button_mode:
            image[at(0, BUTTON_MODE)] = MODES[args.button_mode]
        if args.full_storage:
            first = at_block(SB1_FIRST_SECTION, PARTY + MON_SIZE)
            mon = bytes(image[first:first + MON_SIZE])
            for i in range(2, 6):
                spot = at_block(SB1_FIRST_SECTION, PARTY + MON_SIZE * i)
                image[spot:spot + MON_SIZE] = mon
            struct.pack_into("<I", image, at_block(SB1_FIRST_SECTION, PARTY_COUNT), 6)
            box_mon = mon[:BOX_MON_SIZE]
            for slot_index in range(BOX_SLOTS):
                for byte, value in enumerate(box_mon):
                    image[at_block(STORAGE_FIRST_SECTION, 1 + slot_index * BOX_MON_SIZE + byte)] = value
        for section in touched:
            struct.pack_into("<H", image, starts[section] + 0xFF6,
                             layout["checksum"](image[starts[section]:starts[section] + SIZES[section]]))
        assert layout["read_slot"](image, slot)[0] is not None
    with open(args.dst, "xb") as out:
        out.write(image)


main()
