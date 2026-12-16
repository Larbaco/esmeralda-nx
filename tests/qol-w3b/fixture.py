"""A disposable fixture from a replay's GBA save, for tests/qol-w3b/run.sh.

  fixture.py IN.sav OUT.sav EDIT...

EDIT is one of (names are pret constants):
  flag:FLAG_X               set the flag
  clearflag:FLAG_X          clear it
  var:VAR_X:N               set the variable
  item:ITEM_X:N             N of the item in its bag pocket (a new slot or the item's)
  fillitems:N               N distinct Items pocket fillers (ITEM_X_ACCURACY..), the pocket full at 30
  pcitem:ITEM_X:N           N of the item in the PC's item storage
  status:SLOT:STATUS:HP     a party Pokemon's status word and HP
  nomove:SLOT:MOVE_X        forget the move (moves after it shift up)
  warp:MAP_X:X:Y            continue the game at (X, Y) of the map (the continue-game warp)
  tree:BERRY_TREE_X:STAGE:ITEM_X:YIELD   a berry tree's state, not growing
  dex:seen                  every one of the 386 Pokemon seen, nationalMagic set (VAR_NATIONAL_DEX=770
                            and FLAG_SYS_NATIONAL_DEX are the National Pokedex's other two conditions)
Edits the newest valid slot (the one the game loads), fixing each sector's
checksum.
"""
from pathlib import Path
import json
import re
import runpy
import struct
import sys

ROOT = Path(__file__).resolve().parents[2]
layout = runpy.run_path(str(ROOT / "tools/save-facts.py"))
SECTOR, DATA, SIZES = layout["SECTOR"], layout["DATA"], layout["SIZES"]
PRET = ROOT / "third_party/pokeemerald"

ENCRYPTION_KEY = 0xAC                   # SaveBlock2.encryptionKey
PARTY = 0x238                           # SaveBlock1.playerParty
PC_ITEMS = 0x498
POCKETS = {1: (0x560, 30), 2: (0x650, 16), 3: (0x690, 64), 4: (0x790, 46), 5: (0x5D8, 30)}
FLAGS = 0x1270
VARS = 0x139C
BERRY_TREES = 0x169C
SUBSTRUCT_ORDERS = ["GAEM", "GAME", "GEAM", "GEMA", "GMAE", "GMEA", "AGEM", "AGME", "AEGM", "AEMG", "AMGE", "AMEG",
                    "EGAM", "EGMA", "EAGM", "EAMG", "EMGA", "EMAG", "MGAE", "MGEA", "MAGE", "MAEG", "MEGA", "MEAG"]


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
            expr = re.sub(r"\b([A-Z_][A-Z0-9_]*)\b", lambda w: f"({names[w.group(1)]})" if w.group(1) in names else w.group(1), expr)
        return eval(expr, {})
    return value


C = constants("include/constants/flags.h", "include/constants/vars.h", "include/constants/items.h", "include/constants/moves.h",
              "include/constants/berry.h", "include/constants/opponents.h", "include/constants/rematches.h")
def map_id(name):
    groups = json.loads((PRET / "data/maps/map_groups.json").read_text())
    for group, group_name in enumerate(groups["group_order"]):
        for num, map_name in enumerate(groups[group_name]):
            if json.loads((PRET / "data/maps" / map_name / "map.json").read_text())["id"] == name:
                return group, num
    raise SystemExit(f"no map {name}")


POCKET_OF = {}
for line in (PRET / "src/data/items.h").read_text().split("[ITEM_")[1:]:
    item = "ITEM_" + line.split("]")[0]
    m = re.search(r"\.pocket = (POCKET_\w+)", line)
    if m:
        POCKET_OF[item] = {"POCKET_ITEMS": 1, "POCKET_POKE_BALLS": 2, "POCKET_TM_HM": 3, "POCKET_BERRIES": 4,
                           "POCKET_KEY_ITEMS": 5}[m.group(1)]


def edit_slot(image, slot, edits):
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

    def u16(offset, value=None):
        if value is None:
            return struct.unpack_from("<H", image, at(offset))[0]
        struct.pack_into("<H", image, at(offset), value)

    def u8(offset, value=None):
        if value is None:
            return image[at(offset)]
        image[at(offset)] = value

    def add_item(base, count, item, n, encrypted):
        slots = [(u16(base + 4 * i), base + 4 * i) for i in range(count)]
        target = next((o for it, o in slots if it == item), None) or next(o for it, o in slots if it == 0)
        old = u16(target + 2) ^ (key if encrypted else 0) if u16(target) == item else 0
        u16(target, item)
        u16(target + 2, (old + n) ^ (key if encrypted else 0))

    for edit in edits:
        kind, *args = edit.split(":")
        if kind in ("flag", "clearflag"):
            flag = C(args[0])
            byte = u8(FLAGS + flag // 8)
            u8(FLAGS + flag // 8, byte | (1 << flag % 8) if kind == "flag" else byte & ~(1 << flag % 8))
        elif kind == "var":
            u16(VARS + 2 * (C(args[0]) - 0x4000), int(args[1]))
        elif kind == "item":
            base, count = POCKETS[POCKET_OF[args[0]]]
            add_item(base, count, C(args[0]), int(args[1]), True)
        elif kind == "fillitems":
            base, count = POCKETS[1]
            fillers = [C(name) for name in sorted(POCKET_OF) if POCKET_OF[name] == 1]
            have = {u16(base + 4 * i) for i in range(count)}
            for item in fillers:
                if sum(1 for i in range(count) if u16(base + 4 * i)) >= int(args[0]):
                    break
                if item not in have and item != C("ITEM_POTION"):
                    add_item(base, count, item, 1, True)
        elif kind == "pcitem":
            add_item(PC_ITEMS, 50, C(args[0]), int(args[1]), False)
        elif kind == "status":
            mon = PARTY + 100 * int(args[0])
            status = int(args[1], 0)
            for i in range(4):
                u8(mon + 80 + i, (status >> (8 * i)) & 0xFF)
            u16(mon + 86, int(args[2]))
        elif kind == "nomove":
            mon = PARTY + 100 * int(args[0])
            personality = u16(mon) | u16(mon + 2) << 16
            otid = u16(mon + 4) | u16(mon + 6) << 16
            xor = personality ^ otid
            secure = bytearray(48)
            for i in range(12):
                word = (u16(mon + 32 + 4 * i) | u16(mon + 34 + 4 * i) << 16) ^ xor
                struct.pack_into("<I", secure, 4 * i, word)
            attacks = 12 * SUBSTRUCT_ORDERS[personality % 24].index("A")
            moves = list(struct.unpack_from("<4H", secure, attacks))
            pp = list(secure[attacks + 8:attacks + 12])
            i = moves.index(C(args[1]))
            moves = moves[:i] + moves[i + 1:] + [0]
            pp = pp[:i] + pp[i + 1:] + [0]
            struct.pack_into("<4H", secure, attacks, *moves)
            secure[attacks + 8:attacks + 12] = bytes(pp)
            u16(mon + 28, sum(struct.unpack("<24H", secure)) & 0xFFFF)
            for i in range(12):
                word = struct.unpack_from("<I", secure, 4 * i)[0] ^ xor
                u16(mon + 32 + 4 * i, word & 0xFFFF)
                u16(mon + 34 + 4 * i, word >> 16)
        elif kind == "warp":
            group, num = map_id(args[0])
            image[starts[0] + 0x09] |= 1  # SaveBlock2.specialSaveWarpFlags: CONTINUE_GAME_WARP
            touched.add(0)
            u8(0x0C, group)  # SaveBlock1.continueGameWarp
            u8(0x0D, num)
            u8(0x0E, 0xFF)
            u16(0x10, int(args[1]))
            u16(0x12, int(args[2]))
        elif kind == "dex":
            assert args == ["seen"]
            seen = bytes([0xFF] * 48 + [0x03])  # 386 Pokemon
            dex = starts[0] + 0x18  # SaveBlock2.pokedex: nationalMagic at +2, seen[52] at +0x44
            image[dex + 2] = 0xDA
            image[dex + 0x44:dex + 0x44 + len(seen)] = seen
            touched.add(0)
            for i, byte in enumerate(seen):  # a seen flag also needs SaveBlock1.seen1 and seen2
                u8(0x988 + i, byte)
                u8(0x3B24 + i, byte)
        elif kind == "tree":
            tree = BERRY_TREES + 8 * C(args[0])
            berry = C(args[2]) - C("FIRST_BERRY_INDEX") + 1 if args[2] != "NONE" else 0
            u8(tree, berry)
            u8(tree + 1, int(args[1]) | 0x80)  # stopGrowth: the boot clock is not the save's
            u16(tree + 2, 0xFFFF)
            u8(tree + 4, int(args[3]))
            u8(tree + 5, 0)
        else:
            raise SystemExit(f"unknown edit {edit}")
    for sid in touched:
        struct.pack_into("<H", image, starts[sid] + 0xFF6,
                         layout["checksum"](image[starts[sid]:starts[sid] + SIZES[sid]]))


def main():
    if len(sys.argv) < 3:
        raise SystemExit(__doc__)
    image = bytearray(Path(sys.argv[1]).read_bytes())
    slots = [(layout["read_slot"](image, s)[1], s) for s in range(2) if layout["read_slot"](image, s)[0] is not None]
    slot = max(slots)[1]
    edit_slot(image, slot, sys.argv[3:])
    assert layout["read_slot"](image, slot)[0] is not None
    with open(sys.argv[2], "xb") as out:
        out.write(image)


if __name__ == "__main__":
    main()
