#!/usr/bin/env python3
"""Prints the continue-screen facts of a 128 KiB Emerald flash save.

  tools/save-facts.py SAVE.sav [--json]
  tools/save-facts.py --changes BEFORE.sav A.sav B.sav

Reads the GBA layout (docs/SAVE_LAYOUT.md), the format mGBA and a cartridge
use: picks the save slot with the higher counter whose 14 sectors all hold
their signature and checksum, as src/save.c does, and prints the player's
name, play time, badges, map and position, and the game clock (RTC plus the
player's offset) when time-based events (berries, daily events) last ran.
Exits 1 when no slot is valid.

--changes compares two saves made from BEFORE with the same inputs (one
native, one by mGBA): per block, the bytes that only one of them changed.
Two regions are left out, since they differ for known reasons: the live
object events (NPCs wander by RNG, which lag frames change, DECISIONS.md D4)
and the object event templates' script pointers (exported as 0 natively,
SAVE_LAYOUT.md). Exits 1 if any other byte differs.
"""
import json
import pathlib
import struct
import sys

SECTOR = 0x1000
DATA = 3968
SIGNATURE = 0x08012025
SECTORS_PER_SLOT = 14
# sSaveSlotLayout: sector id -> bytes of data (SaveBlock2 3884, SaveBlock1
# 15752 in four, PokemonStorage 33744 in nine).
SIZES = [3884] + [DATA, DATA, DATA, 15752 - 3 * DATA] + [DATA] * 8 + [33744 - 8 * DATA]

PRET = pathlib.Path(__file__).resolve().parent.parent / "third_party" / "pokeemerald"

FLAGS = 0x1270           # SaveBlock1.flags
OBJECT_EVENTS = range(0xA30, 0xC70)  # SaveBlock1.objectEvents
TEMPLATES, TEMPLATE_SIZE, TEMPLATE_SCRIPT = 0xC70, 24, 16  # objectEventTemplates[64]
FLAG_BADGE01_GET = 0x867


def checksum(data):
    total = sum(struct.unpack_from("<%dI" % (len(data) // 4), data))
    return ((total >> 16) + total) & 0xFFFF


def read_slot(image, slot):
    """{sector id: data bytes} and the counter, or None if a sector fails or is missing."""
    blocks, counter = {}, None
    for i in range(SECTORS_PER_SLOT):
        sector = image[(slot * SECTORS_PER_SLOT + i) * SECTOR:][:SECTOR]
        sid, check, sig, count = struct.unpack_from("<HHII", sector, 0xFF4)
        if sig != SIGNATURE or sid >= SECTORS_PER_SLOT or check != checksum(sector[:SIZES[sid]]):
            return None, None
        blocks[sid] = sector[:SIZES[sid]]
        counter = count
    if len(blocks) != SECTORS_PER_SLOT:  # one id twice, so another is missing
        return None, None
    return blocks, counter


def valid_slots(image):
    """[(counter, slot)] of the slots a game would load."""
    return [(counter, slot) for slot in (0, 1) for blocks, counter in [read_slot(image, slot)] if blocks is not None]


class Slot:
    """One slot of an image, for the fixture scripts: sector(sid, offset) and at(offset) (a SaveBlock1 byte) give the
    image offset and mark the sector written; done() fixes the checksums of the marked sectors."""

    def __init__(self, image, slot):
        self.image, self.slot, self.starts, self.touched = image, slot, {}, set()
        for i in range(SECTORS_PER_SLOT):
            start = (slot * SECTORS_PER_SLOT + i) * SECTOR
            self.starts[struct.unpack_from("<H", image, start + 0xFF4)[0]] = start
        self.key32 = struct.unpack_from("<I", image, self.starts[0] + 0xAC)[0]  # SaveBlock2.encryptionKey
        self.key = self.key32 & 0xFFFF

    def sector(self, sid, offset):
        self.touched.add(sid)
        return self.starts[sid] + offset

    def at(self, offset):
        block, rest = divmod(offset, DATA)
        return self.sector(block + 1, rest)

    def done(self):
        for sid in self.touched:
            start = self.starts[sid]
            struct.pack_into("<H", self.image, start + 0xFF6, checksum(self.image[start:start + SIZES[sid]]))
        assert read_slot(self.image, self.slot)[0] is not None


def edit_newest(doc, edit_slot):
    """The main of a fixture script `IN.sav OUT.sav EDIT...`: edit_slot(image, slot, edits) on the slot with the
    highest counter: the one the game loads from a whole save whose counter has not wrapped."""
    if len(sys.argv) < 3:
        raise SystemExit(doc)
    image = bytearray(pathlib.Path(sys.argv[1]).read_bytes())
    slots = valid_slots(image)
    if not slots:
        raise SystemExit(f"{sys.argv[1]}: no valid save slot")
    edit_slot(image, max(slots)[1], sys.argv[3:])
    with open(sys.argv[2], "xb") as out:
        out.write(image)


def decode_name(raw):
    out = []
    for b in raw:
        if b == 0xFF:
            break
        if 0xBB <= b <= 0xD4:
            out.append(chr(ord("A") + b - 0xBB))
        elif 0xD5 <= b <= 0xEE:
            out.append(chr(ord("a") + b - 0xD5))
        elif 0xA1 <= b <= 0xAA:
            out.append(chr(ord("0") + b - 0xA1))
        else:
            out.append(" " if b == 0 else "?")
    return "".join(out)


def map_name(group, num):
    groups = json.loads((PRET / "data" / "maps" / "map_groups.json").read_text())
    try:
        return groups[groups["group_order"][group]][num]
    except (IndexError, KeyError):
        return "?"


def newest_slot(path):
    image = pathlib.Path(path).read_bytes()
    if len(image) != 2 * 0x10000:
        raise SystemExit(f"{path}: {len(image)} bytes, not a 128 KiB flash save")
    slots = [read_slot(image, s) for s in (0, 1)]
    valid = [(c, b) for b, c in slots if b is not None]
    if not valid:
        return None, None
    counter, blocks = max(valid, key=lambda v: v[0])
    return counter, {
        "SaveBlock2": blocks[0],
        "SaveBlock1": b"".join(blocks[i] for i in range(1, 5)),
        "PokemonStorage": b"".join(blocks[i] for i in range(5, 14)),
    }


def facts(path):
    counter, blocks = newest_slot(path)
    if blocks is None:
        return None
    sb2, sb1 = blocks["SaveBlock2"], blocks["SaveBlock1"]
    hours, minutes, seconds = struct.unpack_from("<HBB", sb2, 0x0E)
    days, hh, mm, ss = struct.unpack_from("<hbbb", sb2, 0xA0)  # lastBerryTreeUpdate
    x, y = struct.unpack_from("<hh", sb1, 0x00)
    group, num = struct.unpack_from("<bb", sb1, 0x04)
    flags = sb1[FLAGS:]
    badges = sum(1 for f in range(FLAG_BADGE01_GET, FLAG_BADGE01_GET + 8) if flags[f >> 3] >> (f & 7) & 1)
    return {
        "counter": counter,
        "name": decode_name(sb2[:8]),
        "time": f"{hours}:{minutes:02d}:{seconds:02d}",
        "badges": badges,
        "map": f"{group}.{num} {map_name(group, num)}",
        "pos": [x, y],
        "clock": f"{days}d{hh:02d}:{mm:02d}:{ss:02d}",
    }


def excluded(block, offset):
    if block != "SaveBlock1":
        return False
    template = offset - TEMPLATES
    return offset in OBJECT_EVENTS or (
        0 <= template < 64 * TEMPLATE_SIZE and TEMPLATE_SCRIPT <= template % TEMPLATE_SIZE < TEMPLATE_SCRIPT + 4)


def runs(offsets):
    out = []
    for i in offsets:
        if out and out[-1][1] == i:
            out[-1][1] = i + 1
        else:
            out.append([i, i + 1])
    return ", ".join(f"+{a:#x}({b - a})" for a, b in out)


def changes(before_path, a_path, b_path):
    """Prints the bytes only one of A and B changed from BEFORE; True if none."""
    (_, before), (_, a), (_, b) = (newest_slot(p) for p in (before_path, a_path, b_path))
    if None in (before, a, b):
        raise SystemExit("--changes: a save without a valid slot")
    same = True
    for name, old in before.items():
        changed_a = {i for i in range(len(old)) if a[name][i] != old[i]}
        changed_b = {i for i in range(len(old)) if b[name][i] != old[i]}
        skipped = {i for i in changed_a | changed_b if excluded(name, i)}
        only_a, only_b = sorted(changed_a - changed_b - skipped), sorted(changed_b - changed_a - skipped)
        print(f"{name}: A changed {len(changed_a)} bytes, B {len(changed_b)}, left out {len(skipped)}; "
              f"only A {len(only_a)}, only B {len(only_b)}")
        for label, offsets in (("only A", only_a), ("only B", only_b)):
            if offsets:
                print(f"  {label}: {runs(offsets[:64])}")
        same = same and not only_a and not only_b
    return same


def main():
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    if sys.argv[1] == "--changes":
        sys.exit(0 if changes(*sys.argv[2:5]) else 1)
    result = facts(sys.argv[1])
    if result is None:
        print(f"{sys.argv[1]}: no valid save slot")
        sys.exit(1)
    if "--json" in sys.argv[2:]:
        print(json.dumps(result))
    else:
        print(" ".join(f"{k}={v}" for k, v in result.items()))


if __name__ == "__main__":
    main()
