#!/usr/bin/env python3
"""The Area strip of a run (tests/companion/state.sh), against pret's own data and the fixture's Pokedex.

  expect_area.py LOG SAVE PRET_DIR --lang en|pt-BR --seen A,B --owned C,D

LOG is the --companion-log of tests/companion/field.replay on SAVE, whose Pokedex has at least the --seen species seen and the
--owned ones caught (tests/companion/fixture.py dex:; the base save has a few of its own). What is seen and caught is read
from SAVE's bytes by the game's rule (a bit counts when SaveBlock2's and both of SaveBlock1's copies agree), then the
expectation is made from pret's source and never from the game:
src/data/wild_encounters.json (the land, water, rock smash and fishing tables, in that order) of every map whose
data/maps/*/map.json has the same region map section as the place, keeping the species whose bit is set, each once.
Checks, on every snapshot with a place: the strip is exactly that; no species that is not seen is ever in it; no
snapshot of the title screen has one. Prints one line per mismatch and exits 1 if there is any.
"""
import argparse
import json
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.dont_write_bytecode = True
sys.path.insert(0, str(HERE))
import names  # noqa: E402
import runpy  # noqa: E402

fixture = runpy.run_path(str(HERE / "fixture.py"))
facts = runpy.run_path(str(HERE.parents[1] / "tools/save-facts.py"))
SEEN1, SEEN2, POKEDEX = 0x988, 0x3B24, 0x18  # SaveBlock1.seen1, seen2; SaveBlock2.pokedex (owned +0x10, seen +0x44)


def pokedex_of(save, species_names):
    """{species: (seen, owned)} from the save's bytes, counting a bit only when its three copies agree."""
    image = Path(save).read_bytes()
    best = max((c, b) for b, c in (facts["read_slot"](image, s) for s in (0, 1)) if b is not None)[1]
    sb2, sb1 = best[0], b"".join(best[i] for i in range(1, 5))
    out = {}
    for name in species_names:
        n = fixture["national_number"](name)
        bit = lambda table, base: (table[base + (n - 1) // 8] >> ((n - 1) % 8)) & 1
        seen, owned = bit(sb2, POKEDEX + 0x44), bit(sb2, POKEDEX + 0x10)
        s1, s2 = bit(sb1, SEEN1), bit(sb1, SEEN2)
        out[name] = (bool(seen and seen == s1 == s2), bool(owned and owned == seen == s1 == s2))
    return out


def maps_of_section(pret, section):
    return {json.loads(f.read_text())["id"] for f in (Path(pret) / "data/maps").glob("*/map.json")
            if json.loads(f.read_text()).get("region_map_section") == section}


def expected(pret, section, seen, owned):
    maps = maps_of_section(pret, section)
    data = json.loads((Path(pret) / "src/data/wild_encounters.json").read_text())
    species = []
    for group in data["wild_encounter_groups"]:
        if group["label"] != "gWildMonHeaders":
            continue
        for entry in group["encounters"]:
            if entry["map"] not in maps:
                continue
            for field in ("land_mons", "water_mons", "rock_smash_mons", "fishing_mons"):
                for mon in entry.get(field, {}).get("mons", []):
                    name = mon["species"]
                    if name not in species and name in seen and name != "SPECIES_WYNAUT":
                        species.append(name)
    return [(s, s in owned) for s in species]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("log")
    parser.add_argument("save")
    parser.add_argument("pret")
    parser.add_argument("--lang", required=True)
    parser.add_argument("--seen", default="")
    parser.add_argument("--owned", default="")
    opts = parser.parse_args()
    data = json.loads((Path(opts.pret) / "src/data/wild_encounters.json").read_text())
    every = sorted({m["species"] for g in data["wild_encounter_groups"] for e in g["encounters"]
                    for f in ("land_mons", "water_mons", "rock_smash_mons", "fishing_mons") for m in e.get(f, {}).get("mons", [])})
    dex = pokedex_of(opts.save, every + ["SPECIES_" + s for s in (opts.seen + "," + opts.owned).split(",") if s])
    seen = {k for k, (s, o) in dex.items() if s}
    owned = {k for k, (s, o) in dex.items() if o}
    errors, checked, with_species = [], 0, 0
    for name, want_owned in [(x, False) for x in opts.seen.split(",") if x] + [(x, True) for x in opts.owned.split(",") if x]:
        have = dex["SPECIES_" + name]
        if not have[0] or (want_owned and not have[1]):
            errors.append(f"the save does not have {name} {'caught' if want_owned else 'seen'}: {have}")
    print(f"the save's Pokedex: {len(seen)} wild species seen ({len(owned)} caught) of {len(every)}")
    en = names.english(opts.pret)
    text = names.portuguese(opts.pret) if opts.lang == "pt-BR" else en
    ids = {m[0]: int(m[1]) for m in re.findall(r"#define (SPECIES_\w+)\s+(\d+)\b", (Path(opts.pret) / "include/constants/species.h").read_text())}
    sections = re.findall(r"^\s*(MAPSEC_\w+),", (Path(opts.pret) / "include/constants/region_map_sections.h").read_text(), re.M)
    for line in Path(opts.log).read_text(encoding="utf-8").splitlines():
        d = json.loads(line)
        if d["scene"] == "title":
            continue
        where = d["where"]
        if where is None:
            continue
        checked += 1
        if "area" not in where:
            errors.append(f"seq {d['seq']}: no area in {where['map']}")
            continue
        want = [{"s": ids[s], "n": text["species"][s], "c": int(c)} for s, c in expected(opts.pret, sections[where["mapsec"]], seen, owned)]
        with_species += bool(want)
        if where["area"] != want:
            errors.append(f"seq {d['seq']} {where['map']}: area {where['area']}, want {want}")
        for mon in where["area"]:
            if mon["s"] not in {ids[s] for s in seen}:
                errors.append(f"seq {d['seq']}: {mon['n']} is in the strip and was never seen")
    if checked == 0 or with_species == 0:
        errors.append(f"nothing to check: {checked} snapshots with a place, {with_species} with a species in the strip")
    for e in errors[:20]:
        print(e)
    print(("FAIL" if errors else "ok") + f": {checked} snapshots with a place, {with_species} with species, {len(errors)} mismatches")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
