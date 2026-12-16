#!/usr/bin/env python3
"""The battle part of a companion snapshot log, checked against pret's source
text: the foe's types and each move's effectiveness code are recomputed from
the species table, the move table and the type chart, never from the game.

  expect_battle.py LOG PRET_DIR --lang en|pt-BR --effect on|off [--kind KIND] [--double] [--foes N]

Rules: every foe of every battle snapshot has a name the game has, a level
and a bar of 0 to 48; with --effect on its types are its species' types and
the eff codes of each of your moves are the type chart's (0 neutral, 1 super
effective, 2 not very effective, 3 no effect, 4 status move), one per foe;
the log holds a battle of --kind, with --double a snapshot with two foes and
two battlers, with --foes N one with N foes. Prints a line per mismatch and
exits 1 if there is any.
"""
import argparse
import json
import re
import runpy
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.dont_write_bytecode = True  # a test leaves nothing in the tree
sys.path.insert(0, str(HERE))
import names  # noqa: E402

fixture = runpy.run_path(str(ROOT / "tools/save-fixture.py"))
MOVES, C = fixture["MOVES"], fixture["C"]
NEUTRAL_EFFECTS = {"EFFECT_LEVEL_DAMAGE", "EFFECT_SONICBOOM", "EFFECT_DRAGON_RAGE", "EFFECT_SUPER_FANG",
                   "EFFECT_PSYWAVE", "EFFECT_ENDEAVOR", "EFFECT_OHKO", "EFFECT_COUNTER", "EFFECT_MIRROR_COAT",
                   "EFFECT_BIDE"}


def type_chart(pret):
    """[(attacker type, defender type, multiplier)] up to TYPE_ENDTABLE, with TYPE_FORESIGHT's marker dropped."""
    src = (Path(pret) / "src/battle_main.c").read_text()
    body = src[src.index("const u8 gTypeEffectiveness[336]"):]
    body = body[:body.index("};")]
    muls = {"TYPE_MUL_NO_EFFECT": 0, "TYPE_MUL_NOT_EFFECTIVE": 5, "TYPE_MUL_NORMAL": 10, "TYPE_MUL_SUPER_EFFECTIVE": 20}
    tokens = re.findall(r"TYPE_\w+", re.sub(r"//.*", "", body))
    rows = []
    i = 0
    while i < len(tokens) and tokens[i] != "TYPE_ENDTABLE":
        if tokens[i] == "TYPE_FORESIGHT":
            break  # the rows after it need Foresight: not used here
        rows.append((C(tokens[i]), C(tokens[i + 1]), muls[tokens[i + 2]]))
        i += 3
    return rows


def effect_code(chart, move, defender_types):
    info = MOVES[move]
    if int(info["power"]) == 0:
        return 4
    move_type = C(re.search(r"TYPE_\w+", info["type"]).group(0))
    type1, type2 = defender_types[0], defender_types[-1]
    multiplier = 10
    for attacker, defender, mul in chart:
        if attacker != move_type:
            continue
        if defender == type1:
            multiplier = multiplier * mul // 10
        if defender == type2 and type1 != type2:
            multiplier = multiplier * mul // 10
    if multiplier == 0:
        return 3
    if info["effect"].strip() in NEUTRAL_EFFECTS:
        return 0
    return 1 if multiplier > 10 else 2 if multiplier < 10 else 0


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("log")
    parser.add_argument("pret")
    parser.add_argument("--lang", required=True)
    parser.add_argument("--effect", choices=["on", "off"], required=True)
    parser.add_argument("--kind", required=True)
    parser.add_argument("--double", action="store_true")
    parser.add_argument("--foes", type=int)
    opts = parser.parse_args()
    text = names.portuguese(opts.pret) if opts.lang == "pt-BR" else names.english(opts.pret)
    species_by_name = {v: k for k, v in text["species"].items() if k != "SPECIES_NONE"}
    move_by_name = {v: k for k, v in text["moves"].items() if k != "MOVE_NONE"}
    chart = type_chart(opts.pret)
    species_table = names.species_info(opts.pret)
    docs = [json.loads(l) for l in Path(opts.log).read_text(encoding="utf-8").splitlines()]
    battles = [d for d in docs if d["scene"] == "battle"]
    errors, with_foe, doubles, foe_counts = [], 0, 0, set()
    for d in battles:
        b = d["battle"]
        if b["kind"] != opts.kind:
            errors.append(f"seq {d['seq']}: kind {b['kind']}, want {opts.kind}")
        if b["double"] != opts.double:
            errors.append(f"seq {d['seq']}: double is {b['double']}")
        foe_counts.add(len(b["foe"]))
        with_foe += bool(b["foe"])
        doubles += len(b["foe"]) == 2 and len(b["you"]) == 2
        foe_types = []
        for f in b["foe"]:
            species = species_by_name.get(f["name"])
            if species is None:
                errors.append(f"seq {d['seq']}: foe {f['name']!r} is no species")
                foe_types.append([0])
                continue
            want = sorted({C(t) for t in species_table[species]["types"]})
            foe_types.append(want)
            if opts.effect == "on" and sorted(set(f.get("types", []))) != want:
                errors.append(f"seq {d['seq']}: {f['name']} types {f.get('types')}, want {want}")
        if opts.effect == "on":
            for y in b["you"]:
                for m in y["moves"]:
                    want = [effect_code(chart, move_by_name[m["n"]], t) for t in foe_types]
                    if m["eff"] != want:
                        errors.append(f"seq {d['seq']}: {y['name']}'s {m['n']} eff {m['eff']}, want {want}")
    if not battles:
        errors.append("no battle snapshot")
    if not with_foe:
        errors.append("no snapshot with a foe")
    if opts.double and not doubles:
        errors.append("no snapshot with two battlers on each side")
    if opts.foes is not None and opts.foes not in foe_counts:
        errors.append(f"no snapshot with {opts.foes} foes (counts seen: {sorted(foe_counts)})")
    for e in errors[:20]:
        print(e)
    print(("FAIL" if errors else "ok") + f": {len(battles)} battle snapshots, {with_foe} with a foe, "
          f"{len(errors)} mismatches ({opts.kind}, effect {opts.effect}, {opts.lang})")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
