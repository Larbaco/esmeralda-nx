#!/usr/bin/env python3
"""The snapshot checker must reject what it exists to reject: each text below is
a real snapshot with one fault put in, and tools/companion/check-schema.py must
exit 1 on it (and 0 on the real one).

  negative.py FIELD_LOG BATTLE_LOG CHECKER OUT_DIR

FIELD_LOG is a log of field snapshots with a party and a bag (an Egg among the
Pokemon), BATTLE_LOG one of a battle with foes, both from --companion-log.
"""
import copy
import json
import subprocess
import sys
from pathlib import Path


def last(path, scene, pred=lambda d: True):
    docs = [json.loads(l) for l in Path(path).read_text(encoding="utf-8").splitlines()]
    return [d for d in docs if d["scene"] == scene and pred(d)][-1]


def faults(field, battle):
    """(name, document or raw text, extra checker options)"""
    def edit(doc, fn):
        doc = copy.deepcopy(doc)
        fn(doc)
        return doc

    egg = next(i for i, p in enumerate(field["party"]) if p["egg"])
    mon = next(i for i, p in enumerate(field["party"]) if not p["egg"])
    yield "foe with an hp", edit(battle, lambda d: d["battle"]["foe"][0].update(hp=10)), []
    yield "foe with moves", edit(battle, lambda d: d["battle"]["foe"][0].update(moves=[])), []
    yield "foe with an ability", edit(battle, lambda d: d["battle"]["foe"][0].update(ability="X")), []
    yield "foe with a nature", edit(battle, lambda d: d["battle"]["foe"][0].update(nature="X")), []
    yield "foe types with qol_move_effectiveness off", edit(
        battle, lambda d: d["battle"]["foe"][0].update(types=[0])), ["--effect", "off"]
    yield "no foe types with qol_move_effectiveness on", edit(
        battle, lambda d: d["battle"]["foe"][0].pop("types", None)), ["--effect", "on"]
    yield "eff with qol_move_effectiveness off", edit(
        battle, lambda d: d["battle"]["you"][0]["moves"][0].update(eff=[0])), ["--effect", "off"]
    yield "an eff code out of range", edit(
        battle, lambda d: d["battle"]["you"][0]["moves"][0].update(eff=[9] * len(d["battle"]["foe"]))), []
    yield "a bar above 48", edit(battle, lambda d: d["battle"]["foe"][0].update(bar=49)), []
    yield "an egg with a species", edit(field, lambda d: d["party"][egg].update(species=1)), []
    yield "an egg with moves", edit(field, lambda d: d["party"][egg].update(moves=[])), []
    yield "ivs with qol_summary_ivs off", edit(field, lambda d: d["party"][mon].update(
        ivs=dict(hp=1, atk=1, **{"def": 1}, spa=1, spd=1, spe=1), evs=dict(hp=1, atk=1, **{"def": 1}, spa=1, spd=1, spe=1))), ["--ivs", "off"]
    yield "no ivs with qol_summary_ivs on", copy.deepcopy(field), ["--ivs", "on"]
    yield "friendship", edit(field, lambda d: d["party"][mon].update(friendship=255)), []
    yield "a personality", edit(field, lambda d: d["party"][mon].update(personality=1)), []
    yield "a shiny flag", edit(field, lambda d: d["party"][mon].update(shiny=False)), []
    yield "the title with a party", edit(field, lambda d: d.update(scene="title")), []
    yield "the field with a battle", edit(battle, lambda d: d.update(scene="field")), []
    yield "a battle scene with no battle", edit(battle, lambda d: d.update(battle=None)), []
    yield "a null bag without truncated", edit(field, lambda d: d.update(bag=None)), []
    yield "truncated with a bag", edit(field, lambda d: d.update(truncated=True)), []
    yield "a wrong language", copy.deepcopy(field), ["--lang", "pt-BR" if field["lang"] == "en" else "en"]
    yield "a version 2", edit(field, lambda d: d.update(v=2)), []
    yield "slots out of order", edit(field, lambda d: d["party"].reverse()), []
    yield "hp above max", edit(field, lambda d: d["party"][mon].update(hp=d["party"][mon]["max"] + 1)), []
    yield "a status the game has not", edit(field, lambda d: d["party"][mon].update(status="XXX")), []
    yield "seven Pokemon", edit(field, lambda d: d["party"].extend([d["party"][egg]] * 7)), []
    yield "more than 12288 bytes", edit(field, lambda d: d["bag"]["items"].extend({"id": 1, "n": "X" * 40, "q": 1} for _ in range(300))), []
    yield "a control character left in a string", json.dumps(field).replace(field["trainer"]["name"], "A\u0001B").replace("\\u0001", "\x01"), []
    yield "not JSON", "{\"v\":1,", []


def main():
    field_log, battle_log, checker, out = sys.argv[1:5]
    field = last(field_log, "field", lambda d: d["party"] and any(p["egg"] for p in d["party"]) and d["bag"])
    battle = last(battle_log, "battle", lambda d: d["battle"]["foe"] and d["battle"]["you"])
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)
    failures = 0

    def run(name, doc, options, want):
        nonlocal failures
        path = out / (name.replace(" ", "-") + ".json")
        path.write_text(doc if isinstance(doc, str) else json.dumps(doc, separators=(",", ":"), ensure_ascii=False),
                        encoding="utf-8")
        rc = subprocess.run([sys.executable, "-I", checker, *options, str(path)], capture_output=True).returncode
        if rc != want:
            print(f"FAIL {name}: the checker returned {rc}, want {want}")
            failures += 1

    run("the real field snapshot", field, [], 0)
    run("the real battle snapshot", battle, [], 0)
    for name, doc, options in faults(field, battle):
        run(name, doc, options, 1)
    print(("FAIL" if failures else "ok") + ": the checker rejects every fault put into a real snapshot")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
