#!/usr/bin/env python3
"""Applier: writes a catalog into a patched pret build copy.

  apply.py PRET_BUILD_COPY CATALOG_DIR

tools/apply_patches.sh --lang runs it after the patch series, so a language
build is the pinned pret, the patches, and this. For every catalog record with
a `>` text it finds the string by key and replaces its text: `.string` lines
in data/, `_("...")` in src/, `"name"` in the region map JSON. It refuses (exit
1, nothing written) a record that
  - names a key the tree does not have, or whose English (`<` lines) is not
    the tree's: pret changed under the translation, so it needs a look;
  - has a character the patched charmap cannot print, or lacks a {CODE} the
    English has (or has one it does not);
  - has no `<` lines (run `extract.py fill`).
"""
from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import catalog  # noqa: E402
import pretscan  # noqa: E402
import textlib  # noqa: E402


def main() -> int:
    if len(sys.argv) != 3:
        print(__doc__, file=sys.stderr)
        return 2
    root, cat_dir = Path(sys.argv[1]), Path(sys.argv[2])
    recs = catalog.load(cat_dir)
    tree = pretscan.scan(root)
    pretscan.check_unique(tree)
    by_key = {e.key: e for e in tree}
    cm = textlib.Charmap(root / 'charmap.txt')
    wd = textlib.Widths(root / 'src' / 'fonts.c')
    errors: list[str] = []
    replacements: dict[str, str] = {}
    for key, r in recs.items():
        if not r.has_pt:
            continue
        e = by_key.get(key)
        where = f'{r.file}:{r.line}: {key}'
        if e is None:
            errors.append(f'{where}: not in the pret tree')
            continue
        if not r.has_en:
            errors.append(f'{where}: no `<` English lines (run tools/translation/extract.py fill)')
        elif r.en != e.text:
            errors.append(f'{where}: the English changed since this was translated')
        lay = textlib.layout(r.pt, 'normal', cm, wd)
        if lay.bad_chars:
            errors.append(f'{where}: no glyph for {sorted(set(lay.bad_chars))}')
        if (r.opts.get('placeholders') != 'any'
                and textlib.placeholders(r.pt) != textlib.placeholders(e.text)):
            errors.append(f'{where}: placeholders differ from the English')
        replacements[key] = r.pt
    if errors:
        print(f'apply.py: {len(errors)} problem(s), nothing written:', file=sys.stderr)
        for m in errors[:40]:
            print('  ' + m, file=sys.stderr)
        if len(errors) > 40:
            print(f'  ... and {len(errors) - 40} more', file=sys.stderr)
        return 1
    n = pretscan.apply_text(root, replacements)
    print(f'apply.py: {n} string(s) written into {root}')
    set_language(root, cat_dir.name)
    return 0


# The patched tree's language predicates (patch 0111, include/platform/language.h):
# each language's catalog turns its own to 1. A catalog directory with no
# predicate (a language the code does not special-case) leaves the file as is.
LANGUAGE_PREDICATES = {'pt-BR': 'PORT_LANG_PTBR'}


def set_language(root: Path, lang: str) -> None:
    macro = LANGUAGE_PREDICATES.get(lang)
    if macro is None:
        return
    header = root / 'include' / 'platform' / 'language.h'
    if not header.exists():
        raise SystemExit(f'apply.py: {header} is missing (patch 0111, the language predicate)')
    text = header.read_text(encoding='utf-8')
    line = f'#define {macro} 0'
    if line not in text:
        raise SystemExit(f'apply.py: {header} has no `{line}`')
    header.write_text(text.replace(line, f'#define {macro} 1'), encoding='utf-8')
    print(f'apply.py: {macro} is 1 in {header.relative_to(root)}')


if __name__ == '__main__':
    sys.exit(main())
