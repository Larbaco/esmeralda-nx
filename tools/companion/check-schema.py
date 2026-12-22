#!/usr/bin/env python3
"""Checks companion snapshots (docs/COMPANION.md, "The snapshot (wire format)").

    check-schema.py [--schema FILE] [--lang en|pt-BR] [--ivs on|off]
                    [--effect on|off] [--control on|off] FILE...

Each FILE is a log of snapshots, one JSON text per line (the host build's
--companion-log), or a single JSON text. Every text must pass the schema
(docs/companion.schema.json, a subset of draft-07: type, properties,
required, items, enum, minimum, maximum, minItems, maxItems,
additionalProperties, plus $ref into definitions and oneOf) and these rules,
which a schema cannot say:

  - at most 12288 bytes, valid UTF-8, no control character unescaped (json.loads);
  - the scene and the sections agree: "title" has nothing but v, seq, lang,
    scene and types set; "field" has a window frame, a trainer, a place, a
    party and a bag and no battle; "battle" has a battle; the bag is null only for the title or
    with "truncated":true after it;
  - the party's slots rise, an egg has the three keys of an egg, HP is at most
    the maximum, a Pokemon's types and moves exist;
  - the foe has only what its health box shows, and nothing the game hides is
    anywhere in the text (friendship, personality, TID/SID, shininess, EXP,
    the clock, save contents);
  - --ivs on: every Pokemon of the party has ivs and evs; off: none has;
  - --effect on: every foe has types and every move of "you" has one eff code
    per foe; off: none has either;
  - --control on: every snapshot has "ctl" (phone control, section 11.4.2) and
    every battler and foe has its battler id "b"; off: none has either. A
    question's fields agree with its kind (an action menu has a cursor 0-3 and
    no moves or targets; a move menu has "mv" moves and a cursor below it; a
    target choice names the battlers it reaches and the cursor is one of them;
    "ctl.b" is the battler of a "you" entry), and nothing outside a battle asks;
  - the map (section 11.8): "cell" and "marks" need the PokeNav, so they only
    ever appear in a "field" or "battle" snapshot; a mark's section id is not
    repeated and has a name (which marks the save's flags allow, and where the
    icon is, tests/companion/expect_region.py checks against the game);
  - --lang: the "lang" field;
  - within a file the seq rises and each line's text after seq differs from the
    line before it.

Prints one line per problem and exits 1 if there is any, else prints a summary.
"""
import argparse
import json
import re
import sys
from pathlib import Path

MAX_BYTES = 12288
HIDDEN_KEYS = {"friendship", "personality", "tid", "sid", "otid", "ot", "shiny", "shininess", "exp", "experience",
               "clock", "time", "rtc", "save", "pid"}
# What the game's health box shows of a foe and nothing else.
FOE_KEYS = {"b", "icon", "pal", "name", "lv", "bar", "status", "gender", "st", "types"}


# --- a validator of the schema subset ------------------------------------------

def type_ok(value, name):
    if name == "object":
        return isinstance(value, dict)
    if name == "array":
        return isinstance(value, list)
    if name == "string":
        return isinstance(value, str)
    if name == "boolean":
        return isinstance(value, bool)
    if name == "null":
        return value is None
    if name == "integer":
        return isinstance(value, int) and not isinstance(value, bool)
    if name == "number":
        return isinstance(value, (int, float)) and not isinstance(value, bool)
    raise SystemExit(f"schema: unknown type {name}")


def validate(value, schema, root, path, errors):
    """Appends "path: problem" to errors; returns whether value matched schema."""
    before = len(errors)
    if "$ref" in schema:
        ref = schema["$ref"]
        if not ref.startswith("#/definitions/"):
            raise SystemExit(f"schema: only #/definitions/NAME is supported, not {ref}")
        return validate(value, root["definitions"][ref[len("#/definitions/"):]], root, path, errors)
    if "type" in schema:
        names = schema["type"] if isinstance(schema["type"], list) else [schema["type"]]
        if not any(type_ok(value, n) for n in names):
            errors.append(f"{path}: not {'/'.join(names)}")
            return False
    if "enum" in schema and not any(value == e and type(value) is type(e) for e in schema["enum"]):
        errors.append(f"{path}: {value!r} not one of {schema['enum']}")
    if isinstance(value, (int, float)) and not isinstance(value, bool):
        if "minimum" in schema and value < schema["minimum"]:
            errors.append(f"{path}: {value} below {schema['minimum']}")
        if "maximum" in schema and value > schema["maximum"]:
            errors.append(f"{path}: {value} above {schema['maximum']}")
    if isinstance(value, list):
        if "minItems" in schema and len(value) < schema["minItems"]:
            errors.append(f"{path}: {len(value)} items, fewer than {schema['minItems']}")
        if "maxItems" in schema and len(value) > schema["maxItems"]:
            errors.append(f"{path}: {len(value)} items, more than {schema['maxItems']}")
        items = schema.get("items")
        for i, item in enumerate(value):
            if isinstance(items, list):
                if i < len(items):
                    validate(item, items[i], root, f"{path}[{i}]", errors)
            elif items is not None:
                validate(item, items, root, f"{path}[{i}]", errors)
    if isinstance(value, dict):
        props = schema.get("properties", {})
        for key in schema.get("required", []):
            if key not in value:
                errors.append(f"{path}: missing {key}")
        for key, item in value.items():
            if key in props:
                validate(item, props[key], root, f"{path}.{key}", errors)
            elif schema.get("additionalProperties") is False:
                errors.append(f"{path}: unexpected key {key}")
            elif isinstance(schema.get("additionalProperties"), dict):
                validate(item, schema["additionalProperties"], root, f"{path}.{key}", errors)
    if "oneOf" in schema:
        matches = 0
        trials = []
        for alt in schema["oneOf"]:
            trial = []
            if validate(value, alt, root, path, trial) and not trial:
                matches += 1
            trials.append(trial)
        if matches != 1:
            errors.append(f"{path}: matches {matches} of the oneOf alternatives ({'; '.join(trials[-1][:2])})")
    return len(errors) == before


# --- the rules the schema cannot say ---------------------------------------------

def walk_keys(value, path=""):
    if isinstance(value, dict):
        for key, item in value.items():
            yield f"{path}.{key}", key
            yield from walk_keys(item, f"{path}.{key}")
    elif isinstance(value, list):
        for i, item in enumerate(value):
            yield from walk_keys(item, f"{path}[{i}]")


def check_rules(doc, text, opts, errors):
    scene = doc["scene"]
    sections = ["frame", "trainer", "where", "party", "battle", "bag"]
    if len(text.encode("utf-8")) > MAX_BYTES:
        errors.append(f"{len(text.encode('utf-8'))} bytes, more than {MAX_BYTES}")
    if opts.lang and doc["lang"] != opts.lang:
        errors.append(f"lang is {doc['lang']}, not {opts.lang}")
    for path, key in walk_keys(doc):
        if key.lower() in HIDDEN_KEYS:
            errors.append(f"{path}: a key the game does not show")
    if scene == "title":
        for s in sections:
            if doc[s] is not None:
                errors.append(f"scene title but {s} is not null")
    else:
        for s in ("frame", "trainer", "where", "party"):
            if doc[s] is None:
                errors.append(f"scene {scene} but {s} is null")
        if scene == "field" and doc["battle"] is not None:
            errors.append("scene field but battle is not null")
        if scene == "battle" and doc["battle"] is None:
            errors.append("scene battle but battle is null")
        if doc["bag"] is None and not doc.get("truncated"):
            errors.append("bag is null without truncated")
    if doc.get("truncated") and doc["bag"] is not None:
        errors.append("truncated but the bag is there")
    if doc.get("truncated") and list(doc).index("truncated") != list(doc).index("bag") + 1:
        errors.append("truncated does not follow bag")
    party = doc["party"] or []
    slots = [p["slot"] for p in party]
    if slots != sorted(set(slots)):
        errors.append(f"party slots {slots} do not rise")
    for p in party:
        if p["egg"]:
            continue
        if p["hp"] > p["max"]:
            errors.append(f"party slot {p['slot']}: hp {p['hp']} above max {p['max']}")
        if ("ivs" in p) != ("evs" in p):
            errors.append(f"party slot {p['slot']}: ivs and evs come together")
        if opts.ivs == "on" and "ivs" not in p:
            errors.append(f"party slot {p['slot']}: no ivs with qol_summary_ivs on")
        if opts.ivs == "off" and ("ivs" in p or "evs" in p):
            errors.append(f"party slot {p['slot']}: ivs with qol_summary_ivs off")
    check_control(doc, opts, errors)
    check_map(doc, errors)
    battle = doc["battle"]
    if battle:
        for b in battle["you"]:
            if b["hp"] > b["max"]:
                errors.append(f"you slot {b['slot']}: hp {b['hp']} above max {b['max']}")
        if battle["kind"] == "safari" and battle["you"]:
            errors.append("a safari battle lists your battlers")
        if not battle["double"] and (len(battle["you"]) > 1 or len(battle["foe"]) > 1):
            errors.append("a single battle with two battlers on a side")
        foes = battle["foe"]
        for f in foes:
            extra = set(f) - FOE_KEYS
            if extra:
                errors.append(f"foe has {sorted(extra)}")
            if opts.effect == "on" and "types" not in f:
                errors.append("foe without types with qol_move_effectiveness on")
            if opts.effect == "off" and "types" in f:
                errors.append("foe types with qol_move_effectiveness off")
        for b in battle["you"]:
            for m in b["moves"]:
                if opts.effect == "on" and "eff" not in m:
                    errors.append(f"move {m['n']}: no eff with qol_move_effectiveness on")
                if "eff" in m and len(m["eff"]) != len(foes):
                    errors.append(f"move {m['n']}: {len(m['eff'])} eff codes for {len(foes)} foes")
                if opts.effect == "off" and "eff" in m:
                    errors.append(f"move {m['n']}: eff with qol_move_effectiveness off")



def check_control(doc, opts, errors):
    """Phone control's part of the snapshot (docs/COMPANION.md, "The routes of phone control"): the "ctl" object and the battler ids."""
    battle = doc.get("battle")
    ctl = doc.get("ctl")
    ids = [e.get("b") for side in ("you", "foe") for e in (battle or {}).get(side, [])]
    if opts.control == "off":
        if ctl is not None:
            errors.append("ctl with phone control off")
        if any(i is not None for i in ids):
            errors.append("a battler id b with phone control off")
    if opts.control == "on":
        if ctl is None:
            errors.append("no ctl with phone control on")
        if battle and any(i is None for i in ids):
            errors.append("a battler without b with phone control on")
    if ctl is None:
        return
    kind = ctl["k"]
    extra = {"b", "cur", "mv", "tg", "back"} & set(ctl)
    if kind is None:
        if extra:
            errors.append(f"ctl: no question but {sorted(extra)}")
        return
    if doc["scene"] != "battle":
        errors.append(f"ctl: a {kind} question outside a battle")
        return
    for key in ("b", "cur", "back"):
        if key not in ctl:
            errors.append(f"ctl: a {kind} question without {key}")
            return
    yours = [e["b"] for e in battle["you"] if "b" in e]
    if ctl["b"] not in yours:
        errors.append(f"ctl: battler {ctl['b']} is not one of yours {yours}")
    if kind == "action":
        if {"mv", "tg"} & set(ctl):
            errors.append("ctl: an action menu with mv or tg")
        if ctl["cur"] > 3:
            errors.append(f"ctl: action cursor {ctl['cur']}")
    elif kind == "move":
        if "mv" not in ctl or "tg" in ctl:
            errors.append("ctl: a move menu has mv and no tg")
        elif ctl["cur"] >= ctl["mv"]:
            errors.append(f"ctl: move cursor {ctl['cur']} past the {ctl['mv']} moves")
        if not ctl["back"]:
            errors.append("ctl: B is always a choice in a move menu")
    elif kind == "target":
        if "tg" not in ctl or "mv" in ctl:
            errors.append("ctl: a target choice has tg and no mv")
        elif ctl["cur"] not in ctl["tg"]:
            errors.append(f"ctl: target cursor {ctl['cur']} is not one of {ctl['tg']}")
        elif ctl["b"] in ctl["tg"] and not battle["double"]:
            errors.append("ctl: a single battle offers the user as a target")
        if not ctl["back"]:
            errors.append("ctl: B is always a choice at a target choice")


def check_map(doc, errors):
    where = doc.get("where")
    if where is None:
        return
    if ("cell" in where or "marks" in where) and doc["scene"] == "title":
        errors.append("a map in the title scene")
    seen = set()
    for m in where.get("marks", []):
        if m["s"] in seen:
            errors.append(f"mark {m['s']} twice")
        seen.add(m["s"])
        if not m["n"]:
            errors.append(f"mark {m['s']} has no name")


def read_texts(path):
    data = Path(path).read_text(encoding="utf-8")
    lines = [l for l in data.splitlines() if l.strip()]
    if len(lines) == 1 or not lines[0].startswith("{"):
        return [(1, data.strip())]
    return list(enumerate(lines, 1))


def main():
    here = Path(__file__).resolve().parent
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--schema", default=str(here.parents[1] / "docs" / "companion.schema.json"))
    parser.add_argument("--lang", choices=["en", "pt-BR"])
    parser.add_argument("--ivs", choices=["on", "off"])
    parser.add_argument("--effect", choices=["on", "off"])
    parser.add_argument("--control", choices=["on", "off"])
    parser.add_argument("files", nargs="+")
    opts = parser.parse_args()
    schema = json.loads(Path(opts.schema).read_text(encoding="utf-8"))
    problems = total = 0
    for path in opts.files:
        last_seq, last_body = 0, None
        for number, text in read_texts(path):
            total += 1
            errors = []
            try:
                doc = json.loads(text)
            except ValueError as e:
                print(f"{path}:{number}: not JSON: {e}")
                problems += 1
                continue
            if validate(doc, schema, schema, "$", errors):
                check_rules(doc, text, opts, errors)
                body = re.sub(r'^\{"v":\d+,"seq":\d+,', "", text)
                if doc["seq"] <= last_seq:
                    errors.append(f"seq {doc['seq']} does not rise from {last_seq}")
                if body == last_body:
                    errors.append("the same text as the line before, apart from seq")
                last_seq, last_body = doc["seq"], body
            for e in errors:
                print(f"{path}:{number}: {e}")
            problems += bool(errors)
    if problems:
        print(f"FAIL: {problems} of {total} snapshots have problems")
        return 1
    print(f"ok: {total} snapshots pass the schema and the rules")
    return 0


if __name__ == "__main__":
    sys.exit(main())
