#!/usr/bin/env python3
"""A disposable test fixture made from a replay's GBA save (never a
player's): party Pokemon built from pret's tables, a place to continue, the
flags, variables, items and money a scene needs.

  tools/save-fixture.py IN.sav OUT.sav EDIT...

EDIT is one of (names are pret constants):
  mon:SLOT:SPECIES_X:LEVEL:MOVE_A/MOVE_B...[:ITEM_X]
                            a new party Pokemon in SLOT (0-5): the player's
                            own (their OT name and ID, so it obeys), HARDY,
                            IVs 31, no EVs, the species' first ability, its
                            name as nickname, full HP and PP; the party
                            grows to hold it
  stats:SLOT:HP:ATK:DEF:SPE:SPA:SPD
                            override a party Pokemon's stats (HP full); a
                            test's knob, e.g. a long fight of tiny hits
  exp:SLOT:N                N EXP short of the next level
  party:N                   keep the first N party Pokemon
  flag:FLAG_X / clearflag:FLAG_X
  var:VAR_X:N
  item:ITEM_X:N             N more of the item in its bag pocket
  money:N
  warp:MAP_X:X:Y            continue the game at (X, Y) of the map
Edits the newest valid slot (the one the game loads) and fixes each changed
sector's checksum. The output never holds anything the input did not, but
for numbers and names read from pret's source tree.
"""
from pathlib import Path
import json
import re
import runpy
import struct
import sys

ROOT = Path(__file__).resolve().parents[1]
layout = runpy.run_path(str(ROOT / "tools/save-facts.py"))
SECTOR, DATA, SIZES = layout["SECTOR"], layout["DATA"], layout["SIZES"]
PRET = ROOT / "third_party/pokeemerald"

# SaveBlock2
PLAYER_NAME, PLAYER_GENDER, SPECIAL_WARP_FLAGS, TRAINER_ID, ENCRYPTION_KEY = 0x00, 0x08, 0x09, 0x0A, 0xAC
# SaveBlock1
CONTINUE_WARP = 0x0C
PARTY_COUNT, PARTY, MON_SIZE = 0x234, 0x238, 100
MONEY = 0x490
POCKETS = {1: (0x560, 30), 2: (0x650, 16), 3: (0x690, 64), 4: (0x790, 46), 5: (0x5D8, 30)}
FLAGS, VARS = 0x1270, 0x139C
SUBSTRUCT_ORDERS = ["GAEM", "GAME", "GEAM", "GEMA", "GMAE", "GMEA", "AGEM", "AGME", "AEGM", "AEMG", "AMGE", "AMEG",
                    "EGAM", "EGMA", "EAGM", "EAMG", "EMGA", "EMAG", "MGAE", "MGEA", "MAGE", "MAEG", "MEGA", "MEAG"]
LANGUAGE_ENGLISH, VERSION_EMERALD, ITEM_POKE_BALL = 2, 3, 4


def constants(*headers):
    names = {}
    for header in headers:
        enum = None
        for line in (PRET / header).read_text().splitlines():
            m = re.match(r"#define\s+(\w+)\s+(.+?)\s*(//.*)?$", line)
            if m:
                names[m.group(1)] = m.group(2)
            elif re.match(r"\s*enum\b", line):
                enum = 0
            elif enum is not None and line.startswith("}"):
                enum = None
            elif enum is not None and (m := re.match(r"\s*([A-Z_][A-Z0-9_]*)\s*(?:=\s*([^,]+))?,?", line)):
                if m.group(2):
                    enum = eval(re.sub(r"\b([A-Z_][A-Z0-9_]*)\b", lambda w: names[w.group(1)], m.group(2)), {})
                names[m.group(1)] = str(enum)
                enum += 1

    def value(name):
        expr = names[name]
        for _ in range(8):
            expr = re.sub(r"\b([A-Z_][A-Z0-9_]*)\b",
                          lambda w: f"({names[w.group(1)]})" if w.group(1) in names else w.group(1), expr)
        return eval(expr, {})
    return value


C = constants("include/constants/flags.h", "include/constants/vars.h", "include/constants/items.h",
              "include/constants/moves.h", "include/constants/species.h", "include/constants/pokemon.h",
              "include/constants/abilities.h", "include/constants/opponents.h")


def entries(path, field_re):
    """{'[NAME]': {field: text}} from a designated-initializer table."""
    table = {}
    parts = re.split(r"\n\s*\[(\w+)\]\s*=", (PRET / path).read_text())
    for name, body in zip(parts[1::2], parts[2::2]):
        table[name] = dict(re.findall(field_re, body))
    return table


SPECIES_INFO = entries("src/data/pokemon/species_info.h", r"\.(\w+)\s*=\s*([^,\n]+(?:\{[^}]*\})?)")
MOVES = entries("src/data/battle_moves.h", r"\.(\w+)\s*=\s*([^,\n]+)")


def species_name(species):
    text = (PRET / "src/data/text/species_names.h").read_text()
    name = re.search(rf"\[{species}\]\s*=\s*_\(\"([^\"]*)\"\)", text).group(1)
    charmap = {}
    for line in (PRET / "charmap.txt").read_text().splitlines():
        m = re.match(r"'(.)'\s*=\s*([0-9A-F]{2})$", line)
        if m:
            charmap.setdefault(m.group(1), int(m.group(2), 16))
    return bytes(charmap[c] for c in name)


def exp_for(growth, n):
    cube, square = n ** 3, n * n
    if n <= 1:
        return n
    if growth == "GROWTH_MEDIUM_FAST":
        return cube
    if growth == "GROWTH_MEDIUM_SLOW":
        return 6 * cube // 5 - 15 * square + 100 * n - 140
    if growth == "GROWTH_FAST":
        return 4 * cube // 5
    if growth == "GROWTH_SLOW":
        return 5 * cube // 4
    if growth == "GROWTH_ERRATIC":
        if n <= 50:
            return (100 - n) * cube // 50
        if n <= 68:
            return (150 - n) * cube // 100
        if n <= 98:
            return ((1911 - 10 * n) // 3) * cube // 500
        return (160 - n) * cube // 100
    if growth == "GROWTH_FLUCTUATING":
        if n <= 15:
            return ((n + 1) // 3 + 24) * cube // 50
        if n <= 36:
            return (n + 14) * cube // 50
        return ((n // 2) + 32) * cube // 50
    raise SystemExit(f"unknown growth rate {growth}")


def stats_for(species, level, iv=31):
    info = SPECIES_INFO[species]
    base = [int(info[k]) for k in ("baseHP", "baseAttack", "baseDefense", "baseSpeed", "baseSpAttack", "baseSpDefense")]
    hp = 1 if species == "SPECIES_SHEDINJA" else (2 * base[0] + iv) * level // 100 + level + 10
    return [hp] + [(2 * b + iv) * level // 100 + 5 for b in base[1:]]  # HARDY: no nature change


def checksum16(secure):
    return sum(struct.unpack("<24H", secure)) & 0xFFFF


def edit_slot(image, slot, edits):
    starts = {}
    for i in range(layout["SECTORS_PER_SLOT"]):
        start = (slot * layout["SECTORS_PER_SLOT"] + i) * SECTOR
        starts[struct.unpack_from("<H", image, start + 0xFF4)[0]] = start
    key32 = struct.unpack_from("<I", image, starts[0] + ENCRYPTION_KEY)[0]
    key = key32 & 0xFFFF
    touched = set()

    def at(offset):
        block, rest = divmod(offset, DATA)
        touched.add(block + 1)
        return starts[block + 1] + rest

    # SaveBlock1 fields never straddle a sector for the sizes used here,
    # except where read byte by byte.
    def put(offset, data):
        for i, b in enumerate(data):
            image[at(offset + i)] = b

    def get(offset, n):
        return bytes(image[at(offset + i)] for i in range(n))

    def u16(offset, value=None):
        if value is None:
            return struct.unpack("<H", get(offset, 2))[0]
        put(offset, struct.pack("<H", value))

    def secure_of(mon):
        raw = get(mon, 80)
        personality, otid = struct.unpack_from("<II", raw)
        xor = personality ^ otid
        secure = bytearray(48)
        for i in range(12):
            struct.pack_into("<I", secure, 4 * i, struct.unpack_from("<I", raw, 32 + 4 * i)[0] ^ xor)
        return personality, otid, secure

    def store_secure(mon, personality, otid, secure):
        put(mon + 28, struct.pack("<H", checksum16(secure)))
        xor = personality ^ otid
        put(mon + 32, b"".join(struct.pack("<I", struct.unpack_from("<I", secure, 4 * i)[0] ^ xor) for i in range(12)))

    def sub(personality, letter):
        return 12 * SUBSTRUCT_ORDERS[personality % 24].index(letter)

    for edit in edits:
        kind, *args = edit.split(":")
        if kind in ("flag", "clearflag"):
            flag = C(args[0])
            byte = get(FLAGS + flag // 8, 1)[0]
            put(FLAGS + flag // 8, [byte | (1 << flag % 8) if kind == "flag" else byte & ~(1 << flag % 8)])
        elif kind == "var":
            u16(VARS + 2 * (C(args[0]) - 0x4000), int(args[1]))
        elif kind == "item":
            pocket = POCKET_OF[args[0]]
            base, count = POCKETS[pocket]
            item = C(args[0])
            slots = [(u16(base + 4 * i), base + 4 * i) for i in range(count)]
            target = next((o for it, o in slots if it == item), None) or next(o for it, o in slots if it == 0)
            old = u16(target + 2) ^ key if u16(target) == item else 0
            u16(target, item)
            u16(target + 2, (old + int(args[1])) ^ key)
        elif kind == "money":
            put(MONEY, struct.pack("<I", int(args[0]) ^ key32))
        elif kind == "warp":
            groups = json.loads((PRET / "data/maps/map_groups.json").read_text())
            found = [(g, n) for g, gname in enumerate(groups["group_order"]) for n, m in enumerate(groups[gname])
                     if json.loads((PRET / "data/maps" / m / "map.json").read_text())["id"] == args[0]]
            if not found:
                raise SystemExit(f"no map {args[0]}")
            image[starts[0] + SPECIAL_WARP_FLAGS] |= 1  # CONTINUE_GAME_WARP
            touched.add(0)
            put(CONTINUE_WARP, struct.pack("<bbbxhh", found[0][0], found[0][1], -1, int(args[1]), int(args[2])))
        elif kind == "party":
            put(PARTY_COUNT, [int(args[0])])
            for i in range(int(args[0]), 6):
                put(PARTY + MON_SIZE * i, bytes(MON_SIZE))
        elif kind == "mon":
            index, species, level = int(args[0]), args[1], int(args[2])
            moves = [C(m) for m in args[3].split("/")] if len(args) > 3 and args[3] else []
            held = C(args[4]) if len(args) > 4 else 0
            sb2 = image[starts[0]:starts[0] + SIZES[0]]
            otid = struct.unpack_from("<I", sb2, TRAINER_ID)[0]
            # HARDY (personality % 25 == 0), not shiny, a different one per slot.
            personality = next(p for p in range(600 * (index + 1), 1 << 32, 25)
                               if ((otid >> 16) ^ (otid & 0xFFFF) ^ (p >> 16) ^ (p & 0xFFFF)) >= 8)
            info = SPECIES_INFO[species]
            secure = bytearray(48)
            g, a, m = sub(personality, "G"), sub(personality, "A"), sub(personality, "M")
            exp = exp_for(info["growthRate"].strip(), level)
            friendship = info["friendship"].strip()
            friendship = int(friendship) if friendship.isdigit() else C(friendship)
            struct.pack_into("<HHIBB", secure, g, C(species), held, exp, 0, friendship)
            pps = [int(MOVES[next(k for k in MOVES if C(k) == mv)]["pp"]) for mv in moves]
            struct.pack_into("<4H4B", secure, a, *(moves + [0] * 4)[:4], *(pps + [0] * 4)[:4])
            ivs = 31 | 31 << 5 | 31 << 10 | 31 << 15 | 31 << 20 | 31 << 25
            gender = sb2[PLAYER_GENDER] & 1
            origin = min(level, 127) | VERSION_EMERALD << 7 | ITEM_POKE_BALL << 11 | gender << 15
            struct.pack_into("<BBHI", secure, m, 0, 0, origin, ivs)
            box = bytearray(80)
            struct.pack_into("<II", box, 0, personality, otid)
            nick = species_name(species)
            box[8:18] = (nick + b"\xFF" * 10)[:10]
            box[18] = LANGUAGE_ENGLISH
            box[19] = 0x02  # hasSpecies
            box[20:27] = sb2[PLAYER_NAME:PLAYER_NAME + 7]
            stats = stats_for(species, level)
            party = struct.pack("<IBBHHHHHHH", 0, level, 0xFF, stats[0], stats[0], *stats[1:])
            mon = PARTY + MON_SIZE * index
            put(mon, bytes(box) + party)
            store_secure(mon, personality, otid, secure)
            count = get(PARTY_COUNT, 1)[0]
            if count < index + 1:
                put(PARTY_COUNT, [index + 1])
        elif kind == "stats":
            mon = PARTY + MON_SIZE * int(args[0])
            hp, *rest = (int(x) for x in args[1:7])
            put(mon + 86, struct.pack("<7H", hp, hp, *rest))
        elif kind == "exp":
            mon = PARTY + MON_SIZE * int(args[0])
            personality, otid, secure = secure_of(mon)
            g = sub(personality, "G")
            species = struct.unpack_from("<H", secure, g)[0]
            name = next(k for k in SPECIES_INFO if k.startswith("SPECIES_") and C(k) == species)
            level = get(mon + 84, 1)[0]
            struct.pack_into("<I", secure, g + 4, exp_for(SPECIES_INFO[name]["growthRate"].strip(), level + 1)
                             - int(args[1]))
            store_secure(mon, personality, otid, secure)
        else:
            raise SystemExit(f"unknown edit {edit}")
    for sid in touched:
        struct.pack_into("<H", image, starts[sid] + 0xFF6,
                         layout["checksum"](image[starts[sid]:starts[sid] + SIZES[sid]]))


POCKET_OF = {}
for _chunk in (PRET / "src/data/items.h").read_text().split("[ITEM_")[1:]:
    _m = re.search(r"\.pocket = (POCKET_\w+)", _chunk)
    if _m:
        POCKET_OF["ITEM_" + _chunk.split("]")[0]] = {"POCKET_ITEMS": 1, "POCKET_POKE_BALLS": 2, "POCKET_TM_HM": 3,
                                                     "POCKET_BERRIES": 4, "POCKET_KEY_ITEMS": 5}[_m.group(1)]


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
