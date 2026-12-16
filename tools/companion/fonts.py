#!/usr/bin/env python3
"""Fetch the companion page's three OFL fonts and write their web subsets.

usage: tools/companion/fonts.py [--cache DIR]
needs: python3 -m venv V && V/bin/pip install fonttools brotli, then run with V/bin/python

Pixelify Sans (names, numbers), Silkscreen (chip labels) and Nunito (the UI) are
SIL OFL 1.1 fonts from google/fonts, fetched at one pinned commit and checked
against the sha256 below. None declares a Reserved Font Name, so subsetting is
allowed; the copyright line and the licence text still travel with every
copy, so they are written next to the fonts.

Writes, under web/companion/:
  fonts/pixelify.woff2 silkscreen.woff2 nunito.woff2   Latin, Latin-1 (every
      Portuguese accent) and the few punctuation marks the page uses; the
      variable fonts keep only the weights the page asks for
  licenses/NAME-OFL.txt                                 the copyright line + OFL, per font
  licenses.txt                                          the three copyright lines + the OFL once

The output is deterministic for one fonttools version. The fonts have no
gender signs, arrows or check marks: the page draws those as SVG.
"""
import argparse
import hashlib
import io
import pathlib
import sys
import urllib.parse
import urllib.request

COMMIT = "99c71a05dd6b9e1224bd42d3ecef52ad91f72f65"
BASE = f"https://raw.githubusercontent.com/google/fonts/{COMMIT}/ofl/"
ROOT = pathlib.Path(__file__).resolve().parents[2]
OUT = ROOT / "web/companion"

# name -> (folder in google/fonts, font file, weight range kept or None)
FONTS = {
    "pixelify": ("pixelifysans", "PixelifySans[wght].ttf", (500, 700)),
    "silkscreen": ("silkscreen", "Silkscreen-Regular.ttf", None),
    "nunito": ("nunito", "Nunito[wght].ttf", (600, 900)),
}
SHA256 = {
    "pixelifysans/PixelifySans[wght].ttf": "9ba86cd010a4de309d263ceff8e8044092c9db7efda869620cb9ff1c4389e8a5",
    "pixelifysans/OFL.txt": "b66ba46f511a851ab09998b5a5a9fdbb102545a3864cb993095e1745996873a7",
    "silkscreen/Silkscreen-Regular.ttf": "c845473330b94c2079ce9af01c51ac8ba2d99c24f4d14c039843bbb8e642ebd8",
    "silkscreen/OFL.txt": "86c5e9c9382cdcc5948704fdfe60f2aa164a719746931219a42736ecd9cefbd3",
    "nunito/Nunito[wght].ttf": "bb55a5ca5c2042335b3991af27c4d0705d0ef41cac6164ac737fd8f2a1e85207",
    "nunito/OFL.txt": "580df76c95a1ec5ab878ceb25bb3d85c6a076804e9c970c8c6972aea775fdf65",
}
LABEL = {"pixelify": "Pixelify Sans", "silkscreen": "Silkscreen", "nunito": "Nunito"}

# Basic Latin, Latin-1, and: en dash, curly quotes, bullet, ellipsis, the times sign, the middle dot
UNICODES = list(range(0x20, 0x7F)) + list(range(0xA0, 0x100)) + [0x2013, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2026]
KEEP_NAMES = [0, 1, 2, 3, 4, 5, 6, 13, 14, 16, 17]


def fetch(path, cache):
    local = cache / path.replace("/", "__")
    if not local.exists():
        url = BASE + urllib.parse.quote(path)
        with urllib.request.urlopen(url, timeout=60) as r:  # noqa: S310 (a fixed https URL)
            local.write_bytes(r.read())
    data = local.read_bytes()
    want = SHA256.get(path, "")
    got = hashlib.sha256(data).hexdigest()
    if want and got != want:
        sys.exit(f"fonts.py: {path} has sha256 {got}, expected {want}")
    if not want:
        print(f'    "{path}": "{got}",')
    return data


def subset(data, weights):
    from fontTools import subset as ftsubset
    from fontTools.ttLib import TTFont
    from fontTools.varLib import instancer

    font = TTFont(io.BytesIO(data), recalcTimestamp=False)
    if weights:
        font = instancer.instantiateVariableFont(font, {"wght": weights}, inplace=False)
        buf = io.BytesIO()  # the subsetter wants the lazily loaded gvar read in full
        font.save(buf)
        font = TTFont(io.BytesIO(buf.getvalue()), recalcTimestamp=False)
    opts = ftsubset.Options()
    opts.flavor = "woff2"
    opts.layout_features = ["kern"]
    opts.hinting = False
    opts.name_IDs = KEEP_NAMES
    opts.notdef_outline = True
    opts.glyph_names = False
    opts.legacy_kern = False
    sub = ftsubset.Subsetter(opts)
    sub.populate(unicodes=UNICODES)
    sub.subset(font)
    out = io.BytesIO()
    font.flavor = "woff2"
    font.save(out)
    return out.getvalue()


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--cache", type=pathlib.Path, default=pathlib.Path("/tmp/companion-fonts-cache"))
    a = ap.parse_args()
    try:
        import brotli  # noqa: F401
        import fontTools  # noqa: F401
    except ImportError:
        sys.exit("fonts.py: needs fonttools and brotli (python3 -m venv V; V/bin/pip install fonttools brotli)")
    a.cache.mkdir(parents=True, exist_ok=True)
    (OUT / "fonts").mkdir(parents=True, exist_ok=True)
    (OUT / "licenses").mkdir(parents=True, exist_ok=True)
    notices, license_body = [], None
    for name, (folder, fname, weights) in FONTS.items():
        woff = subset(fetch(f"{folder}/{fname}", a.cache), weights)
        (OUT / "fonts" / f"{name}.woff2").write_bytes(woff)
        text = fetch(f"{folder}/OFL.txt", a.cache).decode("utf-8").replace("\r\n", "\n").strip() + "\n"
        (OUT / "licenses" / f"{LABEL[name].replace(' ', '')}-OFL.txt").write_text(text, encoding="utf-8")
        copyright_line, _, rest = text.partition("\n")
        notices.append(f"{LABEL[name]}: {copyright_line}")
        # the licence text after the copyright line is the same for every font
        license_body = license_body or rest.lstrip("\n")
        print(f"{name}.woff2 {len(woff)} bytes")
    head = ("Fonts in this page (served from this device, no external request).\n"
            "Each is licensed under the SIL Open Font License 1.1 (below);\n"
            "none declares a Reserved Font Name. The subsets only drop glyphs.\n\n")
    (OUT / "licenses.txt").write_text(head + "\n".join(notices) + "\n\n" + license_body, encoding="utf-8")


if __name__ == "__main__":
    main()
