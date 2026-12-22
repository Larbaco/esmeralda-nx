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
DATA, Slot, valid_slots = layout["DATA"], layout["Slot"], layout["valid_slots"]
BUTTON_MODE = 0x13  # SaveBlock2.optionsButtonMode
PARTY_COUNT, PARTY, MON_SIZE, BOX_MON_SIZE = 0x234, 0x238, 100, 80  # SaveBlock1
STORAGE_FIRST_SECTION = 5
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
    for _, slot in valid_slots(image):
        s = Slot(image, slot)

        def at_storage(offset):
            section, rest = divmod(offset, DATA)
            return s.sector(STORAGE_FIRST_SECTION + section, rest)

        if args.button_mode:
            image[s.sector(0, BUTTON_MODE)] = MODES[args.button_mode]
        if args.full_storage:
            first = s.at(PARTY + MON_SIZE)
            mon = bytes(image[first:first + MON_SIZE])
            for i in range(2, 6):
                spot = s.at(PARTY + MON_SIZE * i)
                image[spot:spot + MON_SIZE] = mon
            struct.pack_into("<I", image, s.at(PARTY_COUNT), 6)
            box_mon = mon[:BOX_MON_SIZE]
            for slot_index in range(BOX_SLOTS):
                for byte, value in enumerate(box_mon):
                    image[at_storage(1 + slot_index * BOX_MON_SIZE + byte)] = value
        s.done()
    with open(args.dst, "xb") as out:
        out.write(image)


main()
