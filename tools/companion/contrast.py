#!/usr/bin/env python3
"""WCAG contrast of the companion page's colour pairs, from the tokens in app.css.

usage: tools/companion/contrast.py [--css web/companion/app.css] [--all]

Reads the three token blocks (`:root` for Day, `:root[data-scheme="night"]`,
`:root[data-scheme="sun"]`; Night and Sun inherit what they do not set), the
type and status chip classes, and checks the pairs the page really draws:
text on its background (4.5:1), and graphics that carry meaning, such as a
frame, a glyph or a status gem (3:1). Prints the worst pair per theme and
exits 1 when a pair fails; --all prints every pair.
"""
import argparse
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]

# (what, foreground token, background token, minimum): text 4.5, a graphic that carries meaning 3
PAIRS = [
    ("body text", "ink", "bg", 4.5), ("body text on a card", "ink", "surface", 4.5), ("body text on a tile", "ink", "surface-2", 4.5),
    ("secondary text", "ink-2", "bg", 4.5), ("secondary text on a card", "ink-2", "surface", 4.5),
    ("secondary text on a tile", "ink-2", "surface-2", 4.5), ("hint text", "ink-3", "bg", 4.5),
    ("note on the party stripes", "ink-2", "stripe", 4.5), ("note on the party wash", "ink-2", "olive", 4.5),
    ("link on the page", "brand-deep", "bg", 4.5), ("text on a pressed button", "brand-ink", "brand", 4.5),
    ("text on a fainted card", "ink", "faint-bg", 4.5), ("secondary text on a fainted card", "ink-2", "faint-bg", 4.5),
    ("tab glyph on party", "on-party", "c-party", 3), ("tab glyph on battle", "on-battle", "c-battle", 3),
    ("tab glyph on where", "on-where", "c-where", 3), ("tab glyph on trainer", "on-trainer", "c-trainer", 3),
    ("tab glyph on bag (man)", "on-bag", "bag-m", 3), ("tab glyph on bag (woman)", "on-bag", "bag-f", 3),
    ("pocket text on its accent (man)", "on-bag", "bag-m", 4.5), ("pocket text on its accent (woman)", "on-bag", "bag-f", 4.5),
    ("pocket outline (man)", "bag-m", "surface", 3), ("pocket outline (woman)", "bag-f", "surface", 3),
    ("LOW label", "white", "low", 4.5),
    ("PP low", "warn-ink", "warn-bg", 4.5), ("PP zero", "err-ink", "err-bg", 4.5), ("notice", "warn-ink", "warn-bg", 4.5),
    ("banner", "err-ink", "err-bg", 4.5),
    ("super effective", "eff1-ink", "eff1-bg", 4.5), ("not very effective", "eff2-ink", "eff2-bg", 4.5),
    ("no effect", "eff3-ink", "eff3-bg", 4.5), ("status move", "eff4-ink", "eff4-bg", 4.5), ("neutral", "ink-2", "surface-2", 4.5),
    ("badge glyph", "badge-on-ink", "badge-on", 3),
    ("male glyph on a card", "male", "surface", 3), ("female glyph on a card", "female", "surface", 3),
    ("male glyph on a fainted card", "male", "faint-bg", 3), ("female glyph on a fainted card", "female", "faint-bg", 3),
    ("'more' arrow", "more", "surface", 3),
    ("gem live", "gem-live", "bg", 3), ("gem reconnecting", "gem-wait", "bg", 3), ("gem no game", "gem-none", "bg", 3),
    ("frame", "line", "bg", 3), ("frame on a card", "line", "surface", 3), ("bar outline", "hp-outline", "surface", 3),
    # v2: the Map tab, the touch menu and the PIN box (the text of a button, the error line and a primary button are pairs above)
    ("tab glyph on map", "on-map", "c-map", 3),
    ("map: a ring for a place you can fly to, on the map's sea", "map-fly", "map-sea", 3), ("map: a ring for a place not visited, on the sea", "map-no", "map-sea", 3),
    ("map: the player's outline on the sea", "map-ink", "map-sea", 3), ("map: the player's fill against its outline", "map-me", "map-ink", 3),
    ("menu: the outline of the asking plate, on the page", "brand", "bg", 3), ("menu: the outline of the asking plate, on a card", "brand", "surface", 3),
    ("menu: the spinner's arc on the page", "brand", "bg", 3), ("menu: a button's outline on the page", "line", "bg", 3),
    ("menu: a flashing button (a refused command)", "err-ink", "err-bg", 4.5), ("menu: tap again to run", "warn-ink", "warn-bg", 4.5),
    ("bar fill, green", "g-body", "hp-track", 3), ("bar fill, yellow", "y-body", "hp-track", 3), ("bar fill, red", "r-body", "hp-track", 3),
]
# graphics only: reported, never failing (the bar's own outline and the LOW label carry the meaning)
INFO = {"bar fill, green", "bar fill, yellow", "bar fill, red"}


def luminance(hex_):
    if len(hex_) == 4:  # #abc
        hex_ = "#" + "".join(c * 2 for c in hex_[1:])
    r, g, b = (int(hex_[i:i + 2], 16) / 255 for i in (1, 3, 5))
    f = lambda c: c / 12.92 if c <= 0.03928 else ((c + 0.055) / 1.055) ** 2.4
    return 0.2126 * f(r) + 0.7152 * f(g) + 0.0722 * f(b)


def ratio(a, b):
    la, lb = sorted((luminance(a), luminance(b)), reverse=True)
    return (la + 0.05) / (lb + 0.05)


def props(block):
    return {m.group(1): m.group(2).strip().lower() for m in re.finditer(r"--([\w-]+):\s*([^;]+);", block)}


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--css", type=pathlib.Path, default=ROOT / "web/companion/app.css")
    ap.add_argument("--all", action="store_true")
    a = ap.parse_args()
    css = a.css.read_text(encoding="utf-8")
    blocks = {}
    for name, sel in (("day", r":root"), ("night", r':root\[data-scheme="night"\]'), ("sun", r':root\[data-scheme="sun"\]')):
        m = re.search(r"(?m)^" + sel + r"\s*\{(.*?)\n\}", css, re.S)
        blocks[name] = props(m.group(1))
    themes = {"day": dict(blocks["day"]), "night": {**blocks["day"], **blocks["night"]}, "sun": {**blocks["day"], **blocks["sun"]}}
    failed = False
    for theme, tok in themes.items():
        tok["white"] = "#ffffff"
        rows = []
        for what, fg, bg, need in PAIRS:
            f, b = tok.get(fg), tok.get(bg)
            if not (f and b and f.startswith("#") and b.startswith("#")):
                continue  # a token this theme sets to something else (transparent): not a pair here
            rows.append((ratio(f, b), what, fg, bg, need))
        text = min((r for r in rows if r[4] == 4.5), key=lambda r: r[0])
        graphic = min((r for r in rows if r[4] == 3 and r[1] not in INFO), key=lambda r: r[0])
        print(f"== {theme}: {len(rows)} pairs; worst text {text[1]} ({text[2]} on {text[3]}) {text[0]:.2f}:1, "
              f"worst graphic {graphic[1]} ({graphic[2]} on {graphic[3]}) {graphic[0]:.2f}:1")
        for r, what, fg, bg, need in sorted(rows):
            bad = r < need and what not in INFO
            failed |= bad
            if a.all or bad or what in INFO:
                print(f"   {'FAIL' if bad else 'info' if what in INFO else 'ok  '} {r:5.2f}:1 (needs {need}) {what}: {fg} on {bg}")
    chips = []
    for m in re.finditer(r"\.(t\d+|st-[A-Z]+)\s*\{\s*--c:\s*(#\w+);\s*--ci:\s*(#\w+);", css):
        chips.append((ratio(m.group(2), m.group(3)), m.group(1)))
    low = min(chips)
    print(f"== chips (every theme): {len(chips)} fills, worst {low[1]} {low[0]:.2f}:1 (needs 4.5)")
    for r, name in sorted(chips):
        if a.all or r < 4.5:
            print(f"   {'FAIL' if r < 4.5 else 'ok  '} {r:5.2f}:1 chip {name}")
        failed |= r < 4.5
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
