#!/usr/bin/env python3
"""Companion test fixtures: what tools/save-fixture.py cannot set on a party
Pokemon or in the bag, for a disposable GBA save (never a player's).

  tests/companion/fixture.py IN.sav OUT.sav EDIT...

EDIT is one of (SLOT is a party slot 0-5; the Pokemon must exist):
  egg:SLOT                  the Pokemon is an Egg
  status:SLOT:N             status1 N (3 sleep, 8 poison, 16 burn, 32 freeze, 64 paralysis, 128 toxic)
  hp:SLOT:N                 current HP
  nick:SLOT:TEXT            nickname (ASCII; the game's charmap)
  jpn:SLOT                  a Japanese-language Pokemon (the game wraps its name in the JPN code)
  ivs:SLOT:HP/ATK/DEF/SPE/SPA/SPD, evs:SLOT:HP/ATK/DEF/SPE/SPA/SPD
  ppup:SLOT:A/B/C/D         PP Ups (0-3) on each move
  ability:SLOT:N            the ability bit
  bag:ITEM_X:N              N more of the item in its pocket (save-fixture's item: cannot name a TM)
  cond:SLOT:COOL/BEAUTY/CUTE/SMART/TOUGH/SHEEN
                            the Pokemon's contest conditions (0-255 each)
  dex:SPECIES_X:seen|owned  the Pokedex's bit for the species, in all the copies the game compares (a bit counts
                            only when SaveBlock2's and both of SaveBlock1's agree)
  shiny:SLOT                the Pokemon's OT ID is made to match its personality, so the game draws it with its rare palette
  frame:N                   the player's FRAME TYPE option (0-19; SaveBlock2 +0x14, bits 3-7)
  bag-full                  every bag pocket full: its first items in pret's order, 99 of each
                            (1 of each key item), so a snapshot with all of it nears the limit of 12 KiB

The output holds nothing the input did not but numbers and names from pret's
tables. Edits the newest valid slot (the one the game loads) and fixes each
changed sector's checksum.
"""
from pathlib import Path
import re
import runpy
import struct
import sys

ROOT = Path(__file__).resolve().parents[2]
layout = runpy.run_path(str(ROOT / "tools/save-facts.py"))
SECTOR, DATA, SIZES = layout["SECTOR"], layout["DATA"], layout["SIZES"]
PRET = ROOT / "third_party/pokeemerald"

ENCRYPTION_KEY = 0xAC  # SaveBlock2
PARTY_COUNT, PARTY, MON_SIZE = 0x234, 0x238, 100  # SaveBlock1
POCKETS = {1: (0x560, 30), 2: (0x650, 16), 3: (0x690, 64), 4: (0x790, 46), 5: (0x5D8, 30)}
SUBSTRUCT_ORDERS = ["GAEM", "GAME", "GEAM", "GEMA", "GMAE", "GMEA", "AGEM", "AGME", "AEGM", "AEMG", "AMGE", "AMEG",
                    "EGAM", "EGMA", "EAGM", "EAMG", "EMGA", "EMAG", "MGAE", "MGEA", "MAGE", "MAEG", "MEGA", "MEAG"]
POCKET_IDS = {"POCKET_ITEMS": 1, "POCKET_POKE_BALLS": 2, "POCKET_TM_HM": 3, "POCKET_BERRIES": 4, "POCKET_KEY_ITEMS": 5}


def charmap():
    table = {}
    for line in (PRET / "charmap.txt").read_text(encoding="utf-8").splitlines():
        if line.startswith("@ Hiragana"):
            break
        m = re.match(r"'(\\?.)'\s*=\s*([0-9A-F]{2})\s*$", line)
        if m:
            table.setdefault(m.group(1).lstrip("\\"), int(m.group(2), 16))
    return table


def item_numbers():
    """{pocket id: [item numbers in pret's order]} and {ITEM_X: (number, pocket id)}."""
    numbers = {m[0]: int(m[1]) for m in re.findall(r"#define (ITEM_\w+)\s+(\d+)\b",
                                                   (PRET / "include/constants/items.h").read_text())}
    pockets = {p: [] for p in POCKETS}
    where = {}
    for chunk in (PRET / "src/data/items.h").read_text().split("[ITEM_")[1:]:
        pocket = re.search(r"\.pocket = (POCKET_\w+)", chunk)
        item = re.search(r"\.itemId = (ITEM_\w+)", chunk)
        if pocket and item and pocket.group(1) in POCKET_IDS and numbers.get(item.group(1)):
            pockets[POCKET_IDS[pocket.group(1)]].append(numbers[item.group(1)])
            where[item.group(1)] = (numbers[item.group(1)], POCKET_IDS[pocket.group(1)])
    return pockets, where


def national_number(species_const):
    """The National Pokedex number of a species, as pret's sSpeciesToNationalPokedexNum has it."""
    species = runpy.run_path(str(ROOT / "tools/save-fixture.py"))["C"](species_const)
    order = {n: i for i, n in enumerate(dict.fromkeys(re.findall(r"^\s*NATIONAL_DEX_(\w+),", (PRET / "include/constants/pokedex.h").read_text(), re.M)))}
    table = re.search(r"sSpeciesToNationalPokedexNum\[NUM_SPECIES - 1\] =\s*\{(.*?)\};", (PRET / "src/pokemon.c").read_text(), re.S).group(1)
    return order[re.findall(r"SPECIES_TO_NATIONAL\((\w+)\)", table)[species - 1]]


def edit_slot(image, slot, edits):
    starts = {}
    for i in range(layout["SECTORS_PER_SLOT"]):
        start = (slot * layout["SECTORS_PER_SLOT"] + i) * SECTOR
        starts[struct.unpack_from("<H", image, start + 0xFF4)[0]] = start
    key32 = struct.unpack_from("<I", image, starts[0] + ENCRYPTION_KEY)[0]
    touched = set()

    def at(offset):
        block, rest = divmod(offset, DATA)
        touched.add(block + 1)
        return starts[block + 1] + rest

    def get(offset, n):
        return bytes(image[at(offset + i)] for i in range(n))

    def put(offset, data):
        for i, b in enumerate(data):
            image[at(offset + i)] = b

    def sub(personality, letter):
        return 12 * SUBSTRUCT_ORDERS[personality % 24].index(letter)

    def open_mon(index):
        mon = PARTY + MON_SIZE * index
        raw = get(mon, 80)
        personality, otid = struct.unpack_from("<II", raw)
        if raw[19] & 0x02 == 0:
            raise SystemExit(f"party slot {index} has no Pokemon")
        secure = bytearray(48)
        for i in range(12):
            struct.pack_into("<I", secure, 4 * i, struct.unpack_from("<I", raw, 32 + 4 * i)[0] ^ personality ^ otid)
        return mon, personality, otid, secure

    def close_mon(mon, personality, otid, secure):
        put(mon + 28, struct.pack("<H", sum(struct.unpack("<24H", secure)) & 0xFFFF))
        put(mon + 32, b"".join(struct.pack("<I", struct.unpack_from("<I", secure, 4 * i)[0] ^ personality ^ otid)
                               for i in range(12)))

    def six(text):
        values = [int(x) for x in text.split("/")]
        if len(values) != 6:
            raise SystemExit(f"{text}: six numbers HP/ATK/DEF/SPE/SPA/SPD")
        return values

    codes = charmap()
    for edit in edits:
        kind, *args = edit.split(":")
        if kind == "bag-full":
            for pocket, items in item_numbers()[0].items():
                base, count = POCKETS[pocket]
                for i in range(count):
                    item = items[i] if i < len(items) else 0
                    quantity = (1 if pocket == 5 else 99) if item else 0
                    put(base + 4 * i, struct.pack("<HH", item, quantity ^ (key32 & 0xFFFF) if item else 0))
            continue
        if kind == "dex":
            n, mask = national_number(args[0]), 0
            mask = 1 << ((n - 1) % 8)
            offset = (n - 1) // 8
            sb2 = starts[0] + 0x18  # SaveBlock2.pokedex: owned at +0x10, seen at +0x44
            for where in ([sb2 + 0x44 + offset] + ([sb2 + 0x10 + offset] if args[1] == "owned" else [])):
                image[where] |= mask
            for base in (0x988, 0x3B24):  # SaveBlock1.seen1 and seen2
                put(base + offset, [get(base + offset, 1)[0] | mask])
            touched.add(0)
            continue
        if kind == "frame":
            word = struct.unpack_from("<H", image, starts[0] + 0x14)[0]
            struct.pack_into("<H", image, starts[0] + 0x14, (word & ~(0x1F << 3)) | (int(args[0]) & 0x1F) << 3)
            touched.add(0)
            continue
        if kind == "bag":
            number, pocket = item_numbers()[1][args[0]]
            base, count = POCKETS[pocket]
            slots = [struct.unpack("<HH", get(base + 4 * i, 4)) for i in range(count)]
            i = next((i for i, (item, _) in enumerate(slots) if item == number), None)
            i = i if i is not None else next(i for i, (item, _) in enumerate(slots) if item == 0)
            have = slots[i][1] ^ (key32 & 0xFFFF) if slots[i][0] == number else 0
            put(base + 4 * i, struct.pack("<HH", number, (have + int(args[1])) ^ (key32 & 0xFFFF)))
            continue
        index = int(args[0])
        mon, personality, otid, secure = open_mon(index)
        g, a, e, m = (sub(personality, c) for c in "GAEM")
        if kind == "egg":
            ivs = struct.unpack_from("<I", secure, m + 4)[0]
            struct.pack_into("<I", secure, m + 4, ivs | 1 << 30)
            put(mon + 19, [get(mon + 19, 1)[0] | 0x04])
        elif kind == "status":
            put(mon + 80, struct.pack("<I", int(args[1])))
        elif kind == "hp":
            put(mon + 86, struct.pack("<H", int(args[1])))
        elif kind == "shiny":
            otid = (((otid & 0xFFFF) ^ (personality >> 16) ^ (personality & 0xFFFF)) << 16) | (otid & 0xFFFF)  # shiny value 0
            put(mon + 4, struct.pack("<I", otid))
        elif kind == "nick":
            text = args[1]
            if len(text) > 10:
                raise SystemExit("a nickname has at most 10 letters")
            put(mon + 8, bytes(codes[c] for c in text) + b"\xff" * (10 - len(text)))
            put(mon + 18, [2])  # English
        elif kind == "jpn":
            put(mon + 8, bytes([0x01, 0x02, 0x03, 0x04, 0x05]) + b"\xff" * 5)  # five kana
            put(mon + 18, [1])  # Japanese
        elif kind in ("ivs", "evs"):
            hp, atk, defense, spe, spa, spd = six(args[1])
            if kind == "ivs":
                word = struct.unpack_from("<I", secure, m + 4)[0] & 0xC0000000
                for shift, v in zip(range(0, 30, 5), (hp, atk, defense, spe, spa, spd)):
                    word |= (v & 31) << shift
                struct.pack_into("<I", secure, m + 4, word)
            else:
                secure[e:e + 6] = bytes((hp, atk, defense, spe, spa, spd))
        elif kind == "cond":
            values = [int(x) for x in args[1].split("/")]
            if len(values) != 6:
                raise SystemExit(f"{args[1]}: six numbers COOL/BEAUTY/CUTE/SMART/TOUGH/SHEEN")
            secure[e + 6:e + 12] = bytes(values)  # SubstructEVsAndConditions: six EVs, then cool .. sheen
        elif kind == "ppup":
            secure[g + 8] = sum(int(v) << 2 * i for i, v in enumerate(args[1].split("/")))
        elif kind == "ability":
            word = struct.unpack_from("<I", secure, m + 4)[0] & 0x7FFFFFFF
            struct.pack_into("<I", secure, m + 4, word | int(args[1]) << 31)
        else:
            raise SystemExit(f"unknown edit {edit}")
        close_mon(mon, personality, otid, secure)
    for sid in touched:
        struct.pack_into("<H", image, starts[sid] + 0xFF6, layout["checksum"](image[starts[sid]:starts[sid] + SIZES[sid]]))


def main():
    if len(sys.argv) < 3:
        raise SystemExit(__doc__)
    image = bytearray(Path(sys.argv[1]).read_bytes())
    slots = [(layout["read_slot"](image, s)[1], s) for s in range(2) if layout["read_slot"](image, s)[0] is not None]
    if not slots:
        raise SystemExit(f"{sys.argv[1]}: no valid save slot")
    slot = max(slots)[1]
    edit_slot(image, slot, sys.argv[3:])
    assert layout["read_slot"](image, slot)[0] is not None
    with open(sys.argv[2], "xb") as out:
        out.write(image)


if __name__ == "__main__":
    main()
