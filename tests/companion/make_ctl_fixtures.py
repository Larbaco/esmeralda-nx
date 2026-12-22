#!/usr/bin/env python3
"""Writes tests/companion/fixtures/control/*.json: snapshots with phone control's part (docs/COMPANION.md, "The routes of phone control": ctl, the battler
ids b, where.cell and where.marks), made from the v1.1 fixtures of the parent folder so that the page's tests (the mock server, the
page tests, the layout and screenshot tools) have every question the touch menu answers and the map to draw. Deterministic; run it
again after a fixture of the parent changes. The files hold what the game's snapshots hold and nothing made up beyond that: the same
fields in the same order, the marks as the game's own names (the Portuguese ones are the overlay's).

  tests/companion/make_ctl_fixtures.py
"""
import json
import pathlib

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE / "fixtures"
OUT = SRC / "control"

MARKS_EN = ["LITTLEROOT TOWN", "OLDALE TOWN", "DEWFORD TOWN", "LAVARIDGE TOWN", "FALLARBOR TOWN", "VERDANTURF TOWN", "PACIFIDLOG TOWN",
            "PETALBURG CITY", "SLATEPORT CITY", "MAUVILLE CITY", "RUSTBORO CITY", "FORTREE CITY", "LILYCOVE CITY", "MOSSDEEP CITY",
            "SOOTOPOLIS CITY", "EVER GRANDE CITY"]
MARKS_PT = ["VILA LITTLEROOT", "VILA OLDALE", "VILA DEWFORD", "VILA LAVARIDGE", "VILA FALLARBOR", "VILA VERDANTURF", "VILA PACIFIDLOG",
            "CIDADE PETALBURG", "CIDADE SLATEPORT", "CIDADE MAUVILLE", "CIDADE RUSTBORO", "CIDADE FORTREE", "CIDADE LILYCOVE",
            "CIDADE MOSSDEEP", "SOOTOPOLIS", "EVER GRANDE"]
VISITED = {0, 1, 7, 8, 10, 2}  # LITTLEROOT, OLDALE, PETALBURG, SLATEPORT, RUSTBORO, DEWFORD


def load(name):
    return json.loads((SRC / name).read_text(encoding="utf-8"))


def put(name, doc):
    OUT.mkdir(exist_ok=True)
    (OUT / name).write_text(json.dumps(doc, ensure_ascii=False, separators=(",", ":")) + "\n", encoding="utf-8")


def with_map(doc, names, frontier=False):
    marks = [{"s": i, "n": n, "f": int(i in VISITED)} for i, n in enumerate(names)]
    if frontier:
        marks += [{"s": 58, "n": "BATTLE FRONTIER", "f": 1}, {"s": 73, "n": "SOUTHERN ISLAND", "f": 0}]
    doc["where"] = {**doc["where"], "cell": [1, 9], "marks": marks}
    return doc


def with_ctl(doc, ctl):
    """ctl comes after battle and before bag (companion_state.c)."""
    out = {}
    for k, v in doc.items():
        if k == "bag":
            out["ctl"] = ctl
        out[k] = v
    return out


def ids(doc, you, foe):
    for side, bs in (("you", you), ("foe", foe)):
        for entry, b in zip(doc["battle"][side], bs):
            entry["b"] = b
    return doc


def effect_on(doc, types_of_foe=(12,)):
    foes = doc["battle"]["foe"]
    for f in foes:
        f["types"] = list(types_of_foe)
    for y in doc["battle"]["you"]:
        for i, m in enumerate(y["moves"]):
            m["eff"] = [[4, 3, 2, 1][i]] * len(foes)
    return doc


def build():
    seq = 200
    field = load("02-field-en.json")
    put("c1-field-map-en.json", with_ctl(with_map({**field, "seq": seq}, MARKS_EN), {"q": 3, "k": None}))
    put("c2-field-map-frontier-en.json", with_ctl(with_map({**field, "seq": seq + 1}, MARKS_EN, frontier=True), {"q": 3, "k": None}))
    put("c3-field-nomap-ctl-en.json", with_ctl({**field, "seq": seq + 2}, {"q": 3, "k": None}))

    wild = load("04-wild-en.json")
    put("c4-action-en.json", with_ctl(ids({**wild, "seq": seq + 3}, [0], [1]), {"q": 5, "k": "action", "b": 0, "cur": 0, "back": False, "last": {"n": 4, "r": "done"}}))
    put("c5-move-en.json", with_ctl(effect_on(ids({**wild, "seq": seq + 4}, [0], [1])), {"q": 6, "k": "move", "b": 0, "cur": 1, "mv": 4, "back": True, "last": {"n": 5, "r": "done"}}))
    put("c6-wait-en.json", with_ctl(ids({**wild, "seq": seq + 5}, [0], [1]), {"q": 6, "k": None, "last": {"n": 6, "r": "done"}}))
    put("c7-sent-en.json", with_ctl(ids({**wild, "seq": seq + 6}, [0], [1]), {"q": 5, "k": "action", "b": 0, "cur": 3, "back": False, "last": {"n": 4, "r": "run"}}))

    double = load("05-double-trainer-en.json")
    put("c8-target-double-en.json", with_ctl(ids({**double, "seq": seq + 7}, [0, 2], [1, 3]), {"q": 9, "k": "target", "b": 0, "cur": 1, "tg": [1, 2, 3], "back": True, "last": {"n": 8, "r": "done"}}))
    put("c9-partner-action-en.json", with_ctl(ids({**double, "seq": seq + 8}, [0, 2], [1, 3]), {"q": 11, "k": "action", "b": 2, "cur": 0, "back": True, "last": {"n": 10, "r": "done"}}))
    put("c10-move-double-en.json", with_ctl(effect_on(ids({**double, "seq": seq + 9}, [0, 2], [1, 3]), (12,)), {"q": 10, "k": "move", "b": 0, "cur": 0, "mv": 4, "back": True, "last": {"n": 9, "r": "done"}}))

    wild_pt = load("10-wild-ptbr.json")
    put("c11-action-ptbr.json", with_ctl(ids({**wild_pt, "seq": seq + 10}, [0], [1]), {"q": 5, "k": "action", "b": 0, "cur": 0, "back": False}))
    put("c12-move-ptbr.json", with_ctl(effect_on(ids({**wild_pt, "seq": seq + 11}, [0], [1])), {"q": 6, "k": "move", "b": 0, "cur": 2, "mv": 4, "back": True}))
    field_pt = load("09-field-ptbr.json")
    put("c13-field-map-ptbr.json", with_ctl(with_map({**field_pt, "seq": seq + 12}, MARKS_PT), {"q": 3, "k": None}))
    double_pt = load("11-double-trainer-ptbr.json")
    put("c14-target-double-ptbr.json", with_ctl(ids({**double_pt, "seq": seq + 13}, [0, 2], [1, 3]), {"q": 9, "k": "target", "b": 0, "cur": 1, "tg": [1, 2, 3], "back": True}))


if __name__ == "__main__":
    build()
    print(f"wrote {len(list(OUT.glob('*.json')))} fixtures to {OUT}")
