"""The game's names, read from pret's own source text and the Portuguese
overlay's tables (the build's patched copy of pret), as an oracle for the
snapshot: what the game says, spelled in UTF-8, with no charmap in between.

  names.py PRET_DIR VECTORS_OUT      the vectors of tests/companion/text_test.c
"""
from pathlib import Path
import re
import sys

STRING = r'_\("((?:[^"\\]|\\.)*)"\)'


def read(pret, path):
    return (Path(pret) / path).read_text(encoding="utf-8")


def table(pret, path, header_regex):
    """{KEY: text} of "[KEY] = _("text")" rows (or "KEY = _(...)" through header_regex)."""
    return {m.group(1): m.group(2) for m in re.finditer(header_regex + r"\s*=\s*" + STRING, read(pret, path))}


ITEM_ALIASES = {}  # [ITEM_TM_DIG] -> ITEM_TM28: the table's key and the item's own constant


def english(pret):
    natures = table(pret, "src/data/text/nature_names.h", r"static const u8 (s\w+NatureName)\[\]")
    order = re.findall(r"\[(NATURE_\w+)\] = (s\w+NatureName)", read(pret, "src/data/text/nature_names.h"))
    map_names = table(pret, "src/data/region_map/region_map_entries.h", r"static const u8 (sMapName_\w+)\[\]")
    map_order = re.findall(r"\[(MAPSEC_\w+)\] = \{[^}]*?\.name = (sMapName_\w+)", read(pret, "src/data/region_map/region_map_entries.h"), re.S)
    items = {}
    for chunk in read(pret, "src/data/items.h").split("[ITEM_")[1:]:
        m = re.search(r"\.name = " + STRING, chunk)
        if m:
            items["ITEM_" + chunk.split("]")[0]] = m.group(1)
            alias = re.search(r"\.itemId = (ITEM_\w+)", chunk)  # a TM is [ITEM_TM_DIG] and ITEM_TM28
            if alias:
                items[alias.group(1)] = m.group(1)
                ITEM_ALIASES["ITEM_" + chunk.split("]")[0]] = alias.group(1)
    return {
        "species": table(pret, "src/data/text/species_names.h", r"\[(SPECIES_\w+)\]"),
        "moves": table(pret, "src/data/text/move_names.h", r"\[(MOVE_\w+)\]"),
        "abilities": table(pret, "src/data/text/abilities.h", r"\[(ABILITY_\w+)\]"),
        "types": table(pret, "src/battle_main.c", r"\[(TYPE_\w+)\]"),
        "natures": {key: natures[var] for key, var in order},
        "mapsecs": {key: map_names[var] for key, var in map_order},
        "items": items,
    }


def species_info(pret):
    """{SPECIES_X: {"types": [TYPE_A, TYPE_B], "abilities": [ABILITY_A, ABILITY_B]}} from species_info.h."""
    out = {}
    parts = re.split(r"\n\s*\[(SPECIES_\w+)\]\s*=", read(pret, "src/data/pokemon/species_info.h"))
    for name, body in zip(parts[1::2], parts[2::2]):
        types = re.search(r"\.types\s*=\s*\{\s*(TYPE_\w+)\s*,\s*(TYPE_\w+)", body)
        abilities = re.search(r"\.abilities\s*=\s*\{\s*(ABILITY_\w+)\s*,\s*(ABILITY_\w+)", body)
        if types and abilities:
            out[name] = {"types": list(types.groups()), "abilities": list(abilities.groups())}
    return out


def portuguese(pret):
    """The English tables with the overlay's rows applied."""
    out = english(pret)
    files = {
        "moves": ("ptbr_src_data_text_move_names_h.inc", r"gMoveNames\[(MOVE_\w+)\]"),
        "abilities": ("ptbr_src_data_text_abilities_h.inc", r"gAbilityNames\[(ABILITY_\w+)\]"),
        "types": ("ptbr_src_battle_main_c.inc", r"gTypeNames\[(TYPE_\w+)\]"),
        "items": ("ptbr_src_data_items_h.inc", r"gItems\[(ITEM_\w+)\]\.name"),
        "mapsecs": ("ptbr_src_region_map_c.inc", r"gRegionMapEntries\[(MAPSEC_\w+)\]\.name"),
    }
    for kind, (name, key) in files.items():
        for m in re.finditer(r"\{" + key + r",\s*\(const u8\[\]\)" + STRING, read(pret, "include/platform/" + name)):
            out[kind][m.group(1)] = m.group(2)
            if kind == "items" and m.group(1) in ITEM_ALIASES:
                out[kind][ITEM_ALIASES[m.group(1)]] = m.group(2)
    natures = read(pret, "include/platform/ptbr_src_data_text_nature_names_h.inc")
    order = dict(re.findall(r"\[(NATURE_\w+)\] = (s\w+NatureName)", read(pret, "src/data/text/nature_names.h")))
    by_var = {var: key for key, var in order.items()}
    for m in re.finditer(r"\{(s\w+NatureName),\s*\(const u8\[\]\)" + STRING, natures):
        out["natures"][by_var[m.group(1)]] = m.group(2)
    return out


def charmap(pret):
    codes = {}
    for line in read(pret, "charmap.txt").splitlines():
        if line.startswith("@ Hiragana"):
            break
        m = re.match(r"'(\\?.)'\s*=\s*([0-9A-F]{2})\s*$", line)
        if m:
            codes.setdefault(m.group(1).lstrip("\\"), int(m.group(2), 16))
    return codes


def ctrl_lengths(pret):
    """The table of GetExtCtrlCodeLength (pret/src/string_util.c), by code."""
    src = read(pret, "src/string_util.c")
    body = src[src.index("u8 GetExtCtrlCodeLength"):]
    body = body[:body.index("};")]
    consts = {m[0]: int(m[1], 16) for m in re.findall(r"#define (EXT_CTRL_CODE_\w+)\s+(0x[0-9A-F]+)",
                                                     read(pret, "include/constants/characters.h"))}
    lengths = {0: 1}
    for name, n in re.findall(r"\[(EXT_CTRL_CODE_\w+)\]\s*=\s*(\d+)", body):
        lengths[consts[name]] = int(n)
    return lengths


def main():
    pret, out = sys.argv[1], sys.argv[2]
    codes = charmap(pret)
    lengths = ctrl_lengths(pret)
    texts = set()
    for language in (english(pret), portuguese(pret)):
        for kind in language.values():
            texts.update(t for t in kind.values() if "{" not in t and "\\" not in t)
    with open(out, "w", encoding="utf-8") as f:
        f.write("CTRL " + " ".join(str(lengths.get(c, 0)) for c in range(max(lengths) + 1)) + "\n")
        for text in sorted(texts):
            # The game stores a typographic apostrophe as the ASCII one's byte.
            data = bytes(codes[c] for c in text) + b"\xff"
            f.write(f"{data.hex()}\t{text}\n")
        # Control codes, a Japanese name, bytes with no text, a cut string.
        cases = [
            ("fc0601bbff", "A"), ("bbfc040102 03bcff".replace(" ", ""), "AB"), ("fd02bbff", "A"),
            ("f701bbff", "A"), ("bbfebcff", "A B"), ("bbfabcfbbdff", "ABC"), ("fc15010203fc16ff", "?"),
            ("fc7fbbff", "A"), ("bb0abcff", "AB"), ("afb0ff", "·…"), ("ff", ""), ("bbbcff", "AB"),
        ]
        for data, text in cases:
            f.write(f"{data}\t{text}\n")
        f.write("CUT 1\tbbbcbd\tA\n")  # max 1 byte, no terminator
        f.write("CUT 4\tfc0601\t\n")    # an argument past max
    print(f"{len(texts) + len(cases)} vectors, {len(lengths)} control code lengths")


if __name__ == "__main__":
    main()
