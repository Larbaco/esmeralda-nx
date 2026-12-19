#!/usr/bin/env python3
"""The expected snapshot of the field fixture (tests/companion/state.sh), made
from pret's source text and from the fixture save's own bytes, never from the
game: a second reading of the same facts that the game's snapshot is compared
with.

  expect.py LOG SAVE PRET_DIR --lang en|pt-BR --ivs on|off

LOG is the --companion-log of tests/companion/field.replay run on SAVE. The
first snapshot of a game with six Pokemon is compared field by field; the last
one (on Route 102) is checked for its place. Prints one line per mismatch and
exits 1 if there is any.
"""
import argparse
import json
import re
import runpy
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.dont_write_bytecode = True  # a test leaves nothing in the tree
sys.path.insert(0, str(HERE))
import names  # noqa: E402

fixture = runpy.run_path(str(ROOT / "tools/save-fixture.py"))
SPECIES_INFO, MOVES, C, stats_for = fixture["SPECIES_INFO"], fixture["MOVES"], fixture["C"], fixture["stats_for"]
layout = runpy.run_path(str(ROOT / "tools/save-facts.py"))

PARTY, MON_SIZE = 0x238, 100
SEEN1, SEEN2 = 0x988, 0x3B24  # SaveBlock1
POKEDEX = 0x18                # SaveBlock2: owned at +0x10, seen at +0x44
ORDERS = ["GAEM", "GAME", "GEAM", "GEMA", "GMAE", "GMEA", "AGEM", "AGME", "AEGM", "AEMG", "AMGE", "AMEG",
          "EGAM", "EGMA", "EAGM", "EAMG", "EMGA", "EMAG", "MGAE", "MGEA", "MAGE", "MAEG", "MEGA", "MEAG"]

# What tests/companion/state.sh builds: slot, species, level, moves and what
# fixture.py then does (the nickname, the Egg, the language, the status, HP).
FIXTURE = [
    dict(species="SPECIES_MUDKIP", level=12, moves=["MOVE_TACKLE", "MOVE_GROWL", "MOVE_WATER_GUN", "MOVE_MUD_SLAP"],
         item="ITEM_ORAN_BERRY", nick="Kira", shiny=True, ppup=[3, 0, 0, 0], evs=dict(hp=4, atk=0, **{"def": 8}, spa=252, spd=0, spe=0)),
    dict(species="SPECIES_RALTS", level=8, moves=["MOVE_GROWL", "MOVE_CONFUSION"], nick="?"),
    dict(species="SPECIES_ABRA", level=10, moves=["MOVE_HIDDEN_POWER", "MOVE_TELEPORT"],
         ivs=dict(hp=31, atk=30, **{"def": 31}, spa=30, spd=30, spe=30)),
    dict(species="SPECIES_UNOWN", level=5, moves=["MOVE_HIDDEN_POWER"]),
    dict(species="SPECIES_TOGEPI", level=1, moves=["MOVE_GROWL"], egg=True),
    dict(species="SPECIES_ZIGZAGOON", level=5, moves=["MOVE_TACKLE", "MOVE_GROWL"], status="PSN", hp=7),
]
BAG = {"items": {"ITEM_POTION": 5, "ITEM_ANTIDOTE": 2}, "berries": {"ITEM_CHERI_BERRY": 3},
       "tms": {"ITEM_TM28": 1, "ITEM_HM01": 1}, "key": {"ITEM_ACRO_BIKE": None}}
IVS_31 = dict(hp=31, atk=31, **{"def": 31}, spa=31, spd=31, spe=31)


def blocks_of(path):
    image = Path(path).read_bytes()
    best = max((c, b) for b, c in (layout["read_slot"](image, s) for s in (0, 1)) if b is not None)[1]
    return best[0], b"".join(best[i] for i in range(1, 5))


def hidden_power_type(iv):
    bits = (iv["hp"] & 1) | (iv["atk"] & 1) << 1 | (iv["def"] & 1) << 2 | (iv["spe"] & 1) << 3 \
        | (iv["spa"] & 1) << 4 | (iv["spd"] & 1) << 5
    t = 15 * bits // 63 + 1
    return t + 1 if t >= 9 else t


def is_shiny(personality, otid):
    """The game's palette rule (GET_SHINY_VALUE < SHINY_ODDS), from the two numbers of the save."""
    return ((otid >> 16) ^ (otid & 0xFFFF) ^ (personality >> 16) ^ (personality & 0xFFFF)) < 8


def gender(species, personality):
    ratio = SPECIES_INFO[species]["genderRatio"].strip()
    m = re.match(r"PERCENT_FEMALE\(([\d.]+)\)", ratio)
    value = min(254, int(float(m.group(1)) * 255 / 100)) if m else C(ratio)
    if value in (0, 254, 255):
        return {0: "M", 254: "F", 255: ""}[value]
    return "F" if value > (personality & 0xFF) else "M"


def dex_counts(sb2, sb1, pret):
    """The trainer card's counts (the Hoenn Pokedex), copies that disagree not counted."""
    order = re.findall(r"^\s*(NATIONAL_DEX_\w+),", (Path(pret) / "include/constants/pokedex.h").read_text(), re.M)
    number = {name: i for i, name in enumerate(dict.fromkeys(order))}
    hoenn = re.findall(r"HOENN_TO_NATIONAL\((\w+)\)", (Path(pret) / "src/pokemon.c").read_text())
    hoenn = [number["NATIONAL_DEX_" + n] for n in hoenn if "NATIONAL_DEX_" + n in number]
    owned_at, seen_at = POKEDEX + 0x10, POKEDEX + 0x44

    def bit(table, base, n):
        return (table[base + (n - 1) // 8] >> ((n - 1) % 8)) & 1

    seen = owned = 0
    for n in hoenn:
        s, o = bit(sb2, seen_at, n), bit(sb2, owned_at, n)
        s1, s2 = bit(sb1, SEEN1, n), bit(sb1, SEEN2, n)
        seen += s and s == s1 == s2
        owned += o and o == s == s1 == s2
    return seen, owned


def expected(save, pret, lang, ivs_on):
    sb2, sb1 = blocks_of(save)
    en = names.english(pret)
    text = names.portuguese(pret) if lang == "pt-BR" else en
    natures = [text["natures"][k] for k in re.findall(r"\[(NATURE_\w+)\] = s\w+NatureName", (Path(pret) / "src/data/text/nature_names.h").read_text())]
    species_table = names.species_info(pret)
    mapsecs = re.findall(r"^\s*(MAPSEC_\w+),", (Path(pret) / "include/constants/region_map_sections.h").read_text(), re.M)
    party = []
    for slot, spec in enumerate(FIXTURE):
        raw = sb1[PARTY + MON_SIZE * slot:][:80]
        personality, otid = struct.unpack_from("<II", raw)
        species = spec["species"]
        info = SPECIES_INFO[species]
        if spec.get("egg"):
            party.append({"slot": slot, "icon": 412, "egg": True})
            continue
        stats = stats_for(species, spec["level"])
        abilities = species_table[species]["abilities"]
        secure = bytearray(48)
        for i in range(12):
            struct.pack_into("<I", secure, 4 * i, struct.unpack_from("<I", raw, 32 + 4 * i)[0] ^ personality ^ otid)
        misc = 12 * ORDERS[personality % 24].index("M")
        ability = abilities[struct.unpack_from("<I", secure, misc + 4)[0] >> 31]
        types = [C(t) for t in species_table[species]["types"]]
        iv = spec.get("ivs", IVS_31)
        icon = C(species)
        if species == "SPECIES_UNOWN":
            letter = ((personality & 0x03000000) >> 18 | (personality & 0x00030000) >> 12
                      | (personality & 0x300) >> 6 | personality & 3) % 28
            icon = C(species) if letter == 0 else C("SPECIES_UNOWN_B") - 1 + letter
        moves = []
        for i, move in enumerate(spec["moves"]):
            pp = int(MOVES[move]["pp"])
            move_type = C(re.search(r"TYPE_\w+", MOVES[move]["type"]).group(0))
            if ivs_on and "EFFECT_HIDDEN_POWER" in MOVES[move]["effect"]:
                move_type = hidden_power_type(iv)
            moves.append({"n": text["moves"][move], "t": move_type, "pp": pp,
                          "max": pp + pp * 20 * spec.get("ppup", [0] * 4)[i] // 100})
        entry = {
            "slot": slot, "icon": icon, **({"pal": 1} if is_shiny(personality, otid) else {}), "egg": False, "species": C(species), "name": text["species"][species],
            "nick": spec.get("nick", text["species"][species]), "lv": spec["level"], "hp": spec.get("hp", stats[0]),
            "max": stats[0], "status": spec.get("status", ""), "gender": gender(species, personality),
            "item": text["items"][spec["item"]] if "item" in spec else "",
            **({"iid": C(spec["item"])} if "item" in spec else {}), "types": sorted(set(types), key=types.index),
            "ability": text["abilities"][ability], "nature": natures[personality % 25],
            "stats": {"atk": stats[1], "def": stats[2], "spa": stats[4], "spd": stats[5], "spe": stats[3]},
            "moves": moves,
        }
        if ivs_on:
            entry["ivs"] = iv
            entry["evs"] = spec.get("evs", dict(hp=0, atk=0, **{"def": 0}, spa=0, spd=0, spe=0))
        party.append(entry)
    seen, owned = dex_counts(sb2, sb1, pret)
    return {
        "types": [text["types"][k] for k in sorted(text["types"], key=lambda k: C(k))],
        "party": party, "dex": {"seen": seen, "owned": owned},
        "trainer_id": sb2[0x0B] << 8 | sb2[0x0A],
        "frame": (sb2[0x14] | sb2[0x15] << 8) >> 3 & 0x1F,
        "bag": {pocket: [{"id": C(i), "n": text["items"][i], **({"q": q} if q is not None else {})} for i, q in items.items()]
                for pocket, items in BAG.items()},
        "name": layout["decode_name"](sb2[:8]), "tm_moves": {"ITEM_TM28": text["moves"]["MOVE_DIG"], "ITEM_HM01": text["moves"]["MOVE_CUT"]},
        "maps": {"town": text["mapsecs"]["MAPSEC_PETALBURG_CITY"], "route": text["mapsecs"]["MAPSEC_ROUTE_102"]},
        "mapsec": {"town": mapsecs.index("MAPSEC_PETALBURG_CITY"), "route": mapsecs.index("MAPSEC_ROUTE_102")},
    }


def diff(path, got, want, out):
    if isinstance(want, dict) and isinstance(got, dict):
        for key in want:
            if key not in got:
                out.append(f"{path}.{key}: missing")
            else:
                diff(f"{path}.{key}", got[key], want[key], out)
        for key in got:
            if key not in want:
                out.append(f"{path}.{key}: unexpected")
    elif isinstance(want, list) and isinstance(got, list):
        if len(want) != len(got):
            out.append(f"{path}: {len(got)} entries, want {len(want)}")
        for i, (g, w) in enumerate(zip(got, want)):
            diff(f"{path}[{i}]", g, w, out)
    elif got != want:
        out.append(f"{path}: {got!r}, want {want!r}")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("log")
    parser.add_argument("save")
    parser.add_argument("pret")
    parser.add_argument("--lang", required=True)
    parser.add_argument("--ivs", choices=["on", "off"], required=True)
    opts = parser.parse_args()
    want = expected(opts.save, opts.pret, opts.lang, opts.ivs == "on")
    docs = [json.loads(l) for l in Path(opts.log).read_text(encoding="utf-8").splitlines()]
    first = next((d for d in docs if d["scene"] == "field" and d["party"] and len(d["party"]) == 6), None)
    last = docs[-1]
    errors = []
    if first is None:
        errors.append("no field snapshot with six Pokemon")
    else:
        got = {"types": first["types"], "party": first["party"], "dex": first["trainer"]["dex"],
               "trainer_id": first["trainer"]["id"], "frame": first["frame"]}
        diff("snapshot", got, {k: want[k] for k in got}, errors)
        for pocket, entries in want["bag"].items():
            have = {e["n"]: e for e in first["bag"][pocket]}  # the base save holds other items too
            for entry in entries:
                if have.get(entry["n"], {}).get("id") != entry["id"]:
                    errors.append(f"bag.{pocket}: {entry['n']} has id {have.get(entry['n'], {}).get('id')}, want {entry['id']}")
                if have.get(entry["n"], {}).get("q") != entry.get("q") or ("q" not in entry and entry["n"] not in have):
                    errors.append(f"bag.{pocket}: {entry} not in {first['bag'][pocket]}")
        tm = {m["n"]: m["mv"] for m in first["bag"]["tms"]}
        for item, move in want["tm_moves"].items():
            if tm.get(want["bag"]["tms"][0]["n"] if item == "ITEM_TM28" else want["bag"]["tms"][1]["n"]) != move:
                errors.append(f"bag.tms: {item} does not teach {move}: {tm}")
        # the player is a boy (Brendan's picture, TRAINER_PIC_BRENDAN) with nothing of the card's four stars yet
        for key, expected_value in (("money", 3200), ("gender", "M"), ("badges", [0] * 8), ("name", want["name"]), ("pic", 71), ("stars", 0)):
            if first["trainer"][key] != expected_value:
                errors.append(f"trainer.{key}: {first['trainer'][key]!r}, want {expected_value!r}")
        if {k: first["where"][k] for k in ("map", "mapsec")} != {"map": want["maps"]["town"], "mapsec": want["mapsec"]["town"]}:
            errors.append(f"where of the first snapshot: {first['where']}")
    if {k: last["where"][k] for k in ("map", "mapsec")} != {"map": want["maps"]["route"], "mapsec": want["mapsec"]["route"]}:
        errors.append(f"where of the last snapshot: {last['where']}")
    for e in errors:
        print(e)
    print(("FAIL" if errors else "ok") + f": {opts.lang}, ivs {opts.ivs}: {len(docs)} snapshots, {len(errors)} mismatches")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
