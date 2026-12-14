#!/usr/bin/env python3
"""The Portuguese glyphs pret's fonts lack: Ã ã Õ õ.

  glyphs.py write PRET_DIR      draw them into the PNGs of pret's five Latin
                                fonts and add their widths and charmap lines
  glyphs.py check PRET_DIR      the tree has exactly what `write` would make
  glyphs.py show PRET_DIR       the new glyphs as text, for every font

pret's charmap has every other letter Portuguese needs (á à â ç é ê í ó ô ú
and the capitals). Each new glyph is its base letter (a A o O) with the
tilde of ñ or Ñ moved on top: the tilde Game Freak drew, in that font's own
size, so it needs no new art. They go in code points that are blank in
all five fonts (0x2F-0x32) and that nothing in pret uses.

patches/0110-*.patch is this tool's output on the pinned pret; `check`
(run by tests/translation/run.sh) keeps the two in step.
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

try:
    from PIL import Image
except ImportError:          # the patch is applied without PIL; only write needs it
    Image = None

FONTS = {
    'normal': ('latin_normal.png', 'gFontNormalLatinGlyphWidths'),
    'small': ('latin_small.png', 'gFontSmallLatinGlyphWidths'),
    'short': ('latin_short.png', 'gFontShortLatinGlyphWidths'),
    'narrow': ('latin_narrow.png', 'gFontNarrowLatinGlyphWidths'),
    'small_narrow': ('latin_small_narrow.png', 'gFontSmallNarrowLatinGlyphWidths'),
}
# new char, its code, the base letter's code, the tilde donor's code, the donor's base
NEW = [
    ('Ã', 0x2F, 0xBB, 0x14, 0xC8),   # A + the tilde of Ñ (over N)
    ('ã', 0x30, 0xD5, 0x29, 0xE2),   # a + the tilde of ñ (over n)
    ('Õ', 0x31, 0xC9, 0x14, 0xC8),   # O
    ('õ', 0x32, 0xE3, 0x29, 0xE2),   # o
]
CHARMAP_AFTER = "'ª'         = 2B\n"
CHARMAP_LINES = "".join(f"'{c}'         = {code:02X}\n" for c, code, *_ in NEW)


def cell(px, g):
    r, c = divmod(g, 16)
    return [[px[c * 16 + x, r * 16 + y] for x in range(16)] for y in range(16)]


def put(px, g, rows):
    r, c = divmod(g, 16)
    for y in range(16):
        for x in range(16):
            px[c * 16 + x, r * 16 + y] = rows[y][x]


def tilde_rows(donor, donor_base, width):
    """The rows where the donor differs from its base letter, inside `width`."""
    rows = []
    for y in range(16):
        if donor[y] != donor_base[y]:
            rows.append(y)
    return rows


def make_glyph(px, base, donor, donor_base):
    b, d, db = cell(px, base), cell(px, donor), cell(px, donor_base)
    out = [row[:] for row in b]
    for y in tilde_rows(d, db, 16):
        # the base letter has nothing in the accent rows (they are all fill)
        out[y] = d[y][:]
    return out


def show(rows, width=8):
    return '\n'.join(''.join('.#o+'[v] for v in row[:width]) for row in rows)


def widths_text(src: str, name: str):
    m = re.search(re.escape(name) + r'\[\]\s*=\s*\{([^}]*)\}', src)
    return m, [int(x) for x in re.findall(r'\d+', m.group(1))]


def build(root: Path):
    """Returns {relative path: new content} for text files and the PNG images."""
    if Image is None:
        raise SystemExit('glyphs.py: Pillow is needed to draw glyphs')
    images = {}
    new_widths: dict[str, list[int]] = {}
    fonts_src = (root / 'src/fonts.c').read_text(encoding='utf-8')
    for font, (png, arr) in FONTS.items():
        im = Image.open(root / 'graphics/fonts' / png)
        px = im.load()
        _, w = widths_text(fonts_src, arr)
        for ch, code, base, donor, donor_base in NEW:
            put(px, code, make_glyph(px, base, donor, donor_base))
            w[code] = w[base]
        images[f'graphics/fonts/{png}'] = im
        new_widths[arr] = w
    return images, new_widths


def w_codes():
    return {code for _, code, *_ in NEW}


def apply_to_tree(root: Path, write: bool) -> bool:
    images, new_widths = build(root)
    fonts_path = root / 'src/fonts.c'
    src = fonts_path.read_text(encoding='utf-8')
    for arr, w in new_widths.items():
        m, old = widths_text(src, arr)
        # edit the numbers in place, so pret's layout and the patch stay small
        body, pieces, last = m.group(1), [], 0
        for i, num in enumerate(re.finditer(r'\d+', body)):
            if i in w_codes() and int(num.group()) != w[i]:
                assert len(num.group()) == len(str(w[i])), 'width changes the column'
                pieces += [body[last:num.start()], str(w[i])]
                last = num.end()
        pieces.append(body[last:])
        src = src[:m.start(1)] + ''.join(pieces) + src[m.end(1):]
    cm_path = root / 'charmap.txt'
    cm = cm_path.read_text(encoding='utf-8')
    if CHARMAP_LINES not in cm:
        cm = cm.replace(CHARMAP_AFTER, CHARMAP_AFTER + CHARMAP_LINES, 1)
    same = (fonts_path.read_text(encoding='utf-8') == src and cm_path.read_text(encoding='utf-8') == cm)
    for rel, im in images.items():
        cur = Image.open(root / rel)
        same = same and list(cur.getdata()) == list(im.getdata())
    if write:
        fonts_path.write_text(src, encoding='utf-8')
        cm_path.write_text(cm, encoding='utf-8')
        for rel, im in images.items():
            im.save(root / rel, optimize=True)
    return same


def main() -> int:
    if len(sys.argv) != 3 or sys.argv[1] not in ('write', 'check', 'show'):
        print(__doc__, file=sys.stderr)
        return 2
    root = Path(sys.argv[2])
    if sys.argv[1] == 'show':
        images, _ = build(root)
        for font, (png, _) in FONTS.items():
            px = images[f'graphics/fonts/{png}'].load()
            for ch, code, *_ in NEW:
                print(f'{font} {ch} 0x{code:02X}\n{show(cell(px, code))}\n')
        return 0
    if sys.argv[1] == 'write':
        apply_to_tree(root, True)
        return 0
    ok = apply_to_tree(root, False)
    print('glyphs: the tree has the Portuguese glyphs' if ok else 'glyphs: the tree differs from `write`')
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
