#!/usr/bin/env python3
"""The Hoenn map of the companion's snapshot (docs/COMPANION.md, "The Hoenn map"): where.marks and where.cell against pret's
own data and the save's flags, never against the game's answer.

  expect_region.py marks LOG SAVE PRET [--no-pokenav]
  expect_region.py positions BUILD OUT_DIR BASE_SAVE PRET

marks: LOG is the --companion-log of a run on SAVE. The expected marks come from pret: the sixteen towns and cities and the
Battle Frontier and the Southern Island, in the order of src/data/region_map/region_map_sections.json, kept when
GetMapsecType (src/region_map.c, read as text) would not say NONE for the save's flags; f is 1 for a town the player has
VISITED (Fly can land there) and for the Frontier once its landmark flag is set. Checked on every snapshot of the log:
there is a map only with the PokeNav (FLAG_SYS_POKENAV_GET), the marks are exactly those, with the names the sections
file gives, a section the game does not mark is never listed, cell is a tile of the 32 x 20 picture.

positions: 30 places (towns, routes, caves, indoors, the sea, the S.S. Tidal's corridor, the Marine Cave's entrance), each
a fixture save of SAVE with the PokeNav and a warp, one headless run each; the cell must be a tile of the picture and, for
every place whose icon the game puts inside a section (the 28 that are not a moving ship or a cave that moves with the
weather), a tile of that section's rectangle. Which section: the map's own region_map_section, or the place
sRegionMap_SpecialPlaceLocations sends it to (Mt. Pyre is Route 122); for a cave the game puts the icon at the place it
was entered from, so the section of the map of the save's escape warp (InitMapBasedOnPlayerLocation reads it for
the underground maps that allow escaping).
Prints one line per mismatch and exits 1 if there is any.
"""
import json
import re
import runpy
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.dont_write_bytecode = True
facts = runpy.run_path(str(ROOT / "tools/save-facts.py"))
FLAGS_OFFSET = 0x1270  # SaveBlock1.flags
OX, OY = 1, 2          # the section grid's offset in the picture (MAPCURSOR_X_MIN, MAPCURSOR_Y_MIN)
errors = []


def err(text):
    errors.append(text)


def flag_reader(save, pret):
    """flag(NAME) -> 0 or 1 from the newest slot of the save, with the numbers of pret's flags.h."""
    names = runpy.run_path(str(ROOT / "tools/save-fixture.py"))["C"]
    image = Path(save).read_bytes()
    best = max((c, b) for b, c in (facts["read_slot"](image, s) for s in (0, 1)) if b is not None)[1]
    sb1 = b"".join(best[i] for i in range(1, 5))

    def flag(name):
        n = names(name)
        return (sb1[FLAGS_OFFSET + n // 8] >> (n % 8)) & 1
    return flag


def sections(pret):
    data = json.loads((Path(pret) / "src/data/region_map/region_map_sections.json").read_text())["map_sections"]
    return data


def mapsec_type_rules(pret):
    """{MAPSEC_X: flag name or None}: the towns' VISITED flags and the two landmarks, read from GetMapsecType's text."""
    text = (Path(pret) / "src/region_map.c").read_text()
    body = text[text.index("static u8 GetMapsecType(mapsec_u16_t mapSecId)\n{"):]
    body = body[:body.index("\n}\n")]
    visited = dict(re.findall(r"case (MAPSEC_\w+):\s*return FlagGet\((FLAG_VISITED_\w+)\) \? MAPSECTYPE_CITY_CANFLY", body))
    frontier = re.search(r"case MAPSEC_BATTLE_FRONTIER:\s*return FlagGet\((FLAG_\w+)\) \? MAPSECTYPE_BATTLE_FRONTIER : MAPSECTYPE_NONE", body).group(1)
    southern = re.search(r"case MAPSEC_SOUTHERN_ISLAND:\s*return FlagGet\((FLAG_\w+)\) \? MAPSECTYPE_ROUTE : MAPSECTYPE_NONE", body).group(1)
    return visited, frontier, southern


def expected_marks(pret, flag):
    visited, frontier, southern = mapsec_type_rules(pret)
    out = []
    for index, sec in enumerate(sections(pret)):
        sid = sec["id"]
        if sid in visited:
            out.append({"s": index, "n": sec["name"], "f": flag(visited[sid])})
        elif sid == "MAPSEC_BATTLE_FRONTIER" and flag(frontier):
            out.append({"s": index, "n": sec["name"], "f": 1})
        elif sid == "MAPSEC_SOUTHERN_ISLAND" and flag(southern):
            out.append({"s": index, "n": sec["name"], "f": 0})
    return out


def check_marks(log, save, pret, no_pokenav=False):
    flag = flag_reader(save, pret)
    pokenav = bool(flag("FLAG_SYS_POKENAV_GET")) and not no_pokenav
    want = expected_marks(pret, flag)
    seen = with_map = 0
    for number, line in enumerate(Path(log).read_text(encoding="utf-8").splitlines(), 1):
        d = json.loads(line)
        where = d.get("where")
        if where is None:
            continue
        seen += 1
        if not pokenav:
            if "cell" in where or "marks" in where:
                err(f"{log}:{number}: a map without the PokeNav")
            continue
        with_map += 1
        if where.get("marks") != want:
            err(f"{log}:{number}: marks {where.get('marks')} but the save's flags give {want}")
        cell = where.get("cell")
        if cell is not None and not (0 <= cell[0] < 32 and 0 <= cell[1] < 20):
            err(f"{log}:{number}: cell {cell} is outside the 32 x 20 picture")
    if seen == 0:
        err(f"{log}: no snapshot with a place")
    if pokenav and with_map == 0:
        err(f"{log}: the PokeNav is the player's but no snapshot has a map")
    return seen, with_map, want


def special_places(pret):
    """{MAPSEC_X: MAPSEC_Y} of sRegionMap_SpecialPlaceLocations (the build is not BUGFIX: the bug stays)."""
    text = (Path(pret) / "src/region_map.c").read_text()
    block = text[text.index("sRegionMap_SpecialPlaceLocations[][2] ="):]
    block = block[:block.index("};")]
    block = re.sub(r"#ifdef BUGFIX.*?#else(.*?)#endif", r"\1", block, flags=re.S)
    return dict(re.findall(r"\{(MAPSEC_\w+),\s+(MAPSEC_\w+)\}", block))


# MAP, a position inside it; "bound" places have no rectangle to be in: their icon moves with the weather or the ship
PLACES = [
    ("MAP_LITTLEROOT_TOWN", "town"), ("MAP_OLDALE_TOWN", "town"), ("MAP_PETALBURG_CITY", "town"), ("MAP_RUSTBORO_CITY", "city"),
    ("MAP_SLATEPORT_CITY", "city"), ("MAP_MAUVILLE_CITY", "city"), ("MAP_LILYCOVE_CITY", "city"), ("MAP_MOSSDEEP_CITY", "city"),
    ("MAP_SOOTOPOLIS_CITY", "city"), ("MAP_EVER_GRANDE_CITY", "city"), ("MAP_FORTREE_CITY", "city"), ("MAP_DEWFORD_TOWN", "town"),
    ("MAP_FALLARBOR_TOWN", "town"), ("MAP_LAVARIDGE_TOWN", "town"), ("MAP_VERDANTURF_TOWN", "town"), ("MAP_PACIFIDLOG_TOWN", "town"),
    ("MAP_ROUTE101", "route"), ("MAP_ROUTE104", "route"), ("MAP_ROUTE110", "route"), ("MAP_ROUTE128", "route"),
    ("MAP_GRANITE_CAVE_1F", "cave"), ("MAP_METEOR_FALLS_1F_1R", "cave"), ("MAP_LITTLEROOT_TOWN_BRENDANS_HOUSE_1F", "indoors"),
    ("MAP_SLATEPORT_CITY_POKEMON_CENTER_1F", "indoors"),
    ("MAP_ROUTE114", "route"), ("MAP_ROUTE121", "route"), ("MAP_ROUTE126", "route"), ("MAP_SS_TIDAL_CORRIDOR", "bound"),
    ("MAP_MARINE_CAVE_ENTRANCE", "bound"), ("MAP_UNDERWATER_ROUTE124", "sea"),
]


def escape_section(save, pret):
    """The region_map_section of the map the save's escapeWarp (SaveBlock1 + 0x24: group, number) names."""
    image = Path(save).read_bytes()
    best = max((c, b) for b, c in (facts["read_slot"](image, s) for s in (0, 1)) if b is not None)[1]
    sb1 = b"".join(best[i] for i in range(1, 5))
    group, number = sb1[0x24], sb1[0x25]
    groups = json.loads((Path(pret) / "data/maps/map_groups.json").read_text())
    folder = groups[groups["group_order"][group]][number]
    return json.loads((Path(pret) / "data/maps" / folder / "map.json").read_text())["region_map_section"]


def map_facts(pret, constant):
    """(map folder, its region_map_section id, its layout's width and height) from pret's data."""
    for f in (Path(pret) / "data/maps").glob("*/map.json"):
        d = json.loads(f.read_text())
        if d["id"] == constant:
            layouts = json.loads((Path(pret) / "data/layouts/layouts.json").read_text())["layouts"]
            lay = next(l for l in layouts if l.get("id") == d["layout"])
            return f.parent.name, d["region_map_section"], lay["width"], lay["height"]
    raise SystemExit(f"no map {constant}")


def positions(build, out, base, pret):
    secs = sections(pret)
    index = {s["id"]: i for i, s in enumerate(secs)}
    special = special_places(pret)
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)
    ran = 0
    for constant, kind in PLACES:
        _, section, width, height = map_facts(pret, constant)
        x, y = width // 2, height // 2
        name = constant.lower()
        save = out / f"{name}.sav"
        save.unlink(missing_ok=True)
        subprocess.run([sys.executable, "-I", str(ROOT / "tools/save-fixture.py"), base, str(save), "flag:FLAG_SYS_POKENAV_GET",
                        f"warp:{constant}:{x}:{y}"], check=True, capture_output=True)
        run = out / name
        run.mkdir(exist_ok=True)
        (run / "settings.txt").write_text("")
        res = subprocess.run([str(Path(build) / "esmeralda"), "--headless", "--mute", "--save", str(save), "--settings", str(run / "settings.txt"),
                              "--replay", str(HERE / "map.replay"), "--replay-out", str(run), "--companion-log", str(run / "snap.log")],
                             capture_output=True, text=True, timeout=240)
        if res.returncode != 0:
            err(f"{constant}: the replay failed (exit {res.returncode}): {res.stdout[-200:]}")
            continue
        snaps = [json.loads(l) for l in (run / "snap.log").read_text().splitlines()]
        snaps = [d for d in snaps if d.get("where") and "cell" in d["where"]]
        if not snaps:
            err(f"{constant}: no snapshot with a cell")
            continue
        where = snaps[-1]["where"]
        cx, cy = where["cell"]
        ran += 1
        if not (0 <= cx < 32 and 0 <= cy < 20):
            err(f"{constant}: cell {where['cell']} is outside the picture")
            continue
        if kind in ("bound", "sea"):
            continue
        target = escape_section(save, pret) if kind == "cave" else section
        target = special.get(target, target)
        s = secs[index[target]]
        sx, sy, sw, sh = s.get("x", 0) + OX, s.get("y", 0) + OY, s.get("width", 1), s.get("height", 1)
        if not (sx <= cx < sx + sw and sy <= cy < sy + sh):
            err(f"{constant} ({section} -> {target}): cell {where['cell']} is outside its section's rectangle "
                f"x {sx}..{sx + sw - 1}, y {sy}..{sy + sh - 1}")
    return ran


def main():
    argv = sys.argv[1:]
    if len(argv) >= 4 and argv[0] == "marks":
        seen, with_map, want = check_marks(argv[1], argv[2], argv[3], no_pokenav="--no-pokenav" in argv)
        print(("FAIL" if errors else "ok") + f": {seen} snapshots with a place, {with_map} with the map, {len(want)} marks expected, "
              f"{len(errors)} mismatches")
    elif len(argv) == 5 and argv[0] == "positions":
        ran = positions(*argv[1:])
        print(("FAIL" if errors else "ok") + f": {ran} of {len(PLACES)} places run, {len(errors)} mismatches")
    else:
        sys.exit(__doc__)
    for e in errors:
        print(e)
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
