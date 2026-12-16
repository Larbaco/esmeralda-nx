#!/usr/bin/env python3
"""A replay's own account of a run (platform/replay_game.c's log lines, an
independent reading of the game's state) against the snapshots of the same run.

  crosscheck.py SNAPSHOT_LOG RUN_LOG PRET_DIR [--battles] [--maps]

--battles  each "battle: KIND FOE Ln vs YOU Lm hp a/b" line has a battle
           snapshot with that foe and lead (name and level), the lead's
           maximum HP and its starting HP; each "battle over" line's party
           (species, level, HP) is the party of the first field snapshot after.
--maps     the places the snapshots name, in order, are places the run walked
           through (RUN_LOG's "map MAP_X" lines), in order: no place is early
           or wrong.
"""
import argparse
import json
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.dont_write_bytecode = True  # a test leaves nothing in the tree
sys.path.insert(0, str(HERE))
import names  # noqa: E402


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("snapshots")
    parser.add_argument("runlog")
    parser.add_argument("pret")
    parser.add_argument("--battles", action="store_true")
    parser.add_argument("--maps", action="store_true")
    opts = parser.parse_args()
    docs = [json.loads(l) for l in Path(opts.snapshots).read_text(encoding="utf-8").splitlines()]
    run = Path(opts.runlog).read_text(encoding="utf-8", errors="replace").splitlines()
    errors = []
    checked = 0
    if opts.battles:
        for i, line in enumerate(run):
            m = re.search(r"battle: (wild|trainer) (\w[\w' -]*?) L(\d+) vs (\w[\w' -]*?) L(\d+) hp (\d+)/(\d+)", line)
            if m:
                kind, foe, foe_lv, you, you_lv, hp, mx = m.groups()
                checked += 1
                found = any(
                    d["scene"] == "battle" and d["battle"]["foe"] and d["battle"]["you"]
                    and d["battle"]["foe"][0]["name"] == foe and d["battle"]["foe"][0]["lv"] == int(foe_lv)
                    and d["battle"]["you"][0]["name"] == you and d["battle"]["you"][0]["lv"] == int(you_lv)
                    and d["battle"]["you"][0]["max"] == int(mx) and d["battle"]["you"][0]["hp"] == int(hp)
                    for d in docs)
                if not found:
                    errors.append(f"no battle snapshot for: {line.strip()}")
            m = re.search(r"battle over: \w+; party (.*)$", line)
            if m:
                party = re.findall(r"([\w' -]+?) L(\d+) hp (\d+)/(\d+)", m.group(1))
                checked += 1
                want = [(n.strip(), int(lv), int(hp), int(mx)) for n, lv, hp, mx in party]
                if not any(d["scene"] == "field" and d["party"] and [
                        (p.get("name"), p.get("lv"), p.get("hp"), p.get("max")) for p in d["party"] if not p["egg"]
                ] == [w for w, p in zip(want, d["party"]) if not p["egg"]] for d in docs):
                    errors.append(f"no field snapshot with the party of: {line.strip()}")
    if opts.maps:
        sections = re.findall(r"^\s*(MAPSEC_\w+),", (Path(opts.pret) / "include/constants/region_map_sections.h").read_text(), re.M)
        mapsec_of = {}
        for path in (Path(opts.pret) / "data/maps").glob("*/map.json"):
            d = json.loads(path.read_text(encoding="utf-8"))
            if "id" in d and "region_map_section" in d:
                mapsec_of[d["id"]] = sections.index(d["region_map_section"])
        walked = []
        for line in run:
            m = re.match(r"\s*\d+\s+map (MAP_\w+) ", line)
            if m and mapsec_of.get(m.group(1)) is not None and (not walked or walked[-1] != mapsec_of[m.group(1)]):
                walked.append(mapsec_of[m.group(1)])
        seen = []
        for d in docs:
            if d["where"] and (not seen or seen[-1] != d["where"]["mapsec"]):
                seen.append(d["where"]["mapsec"])
        it = iter(walked)
        checked += len(seen)
        if not all(any(s == w for w in it) for s in seen):
            errors.append(f"the places {seen} are not in the order of the walk {walked}")
    for e in errors[:20]:
        print(e)
    print(("FAIL" if errors else "ok") + f": {checked} facts of the run compared with the snapshots, {len(errors)} mismatches")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
