#!/usr/bin/env python3
"""Validate the PT-BR catalog against a patched tree and emit the
address overlay in that build copy (tools/apply_patches.sh).

  apply.py PRET_BUILD_COPY CATALOG_DIR

Reject a record before generation if it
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
    generate(root, by_key, replacements)
    print(f'apply.py: {len(replacements)} PT-BR strings in the runtime overlay')
    return 0


def generate(root: Path, entries: dict[str, pretscan.Entry], translations: dict[str, str]) -> None:
    # Keep each C initializer in the unit that defines its English object.
    # That gives us static symbols, type-correct array strides and field
    # offsets on both targets, with no ELF parser or duplicate C declarations.
    groups: dict[str, list[str]] = {}
    labels = []
    map_names = {}
    for key, pt in translations.items():
        entry = entries[key]
        path = entry.file
        expr = key.split(':')[-1]
        if entry.kind == 'inc':
            if not entry.eos or not key.isidentifier():
                raise SystemExit(f'{key}: expected a labeled, terminated script string')
            labels.append(key)
            path = 'src/strings.c'
        elif entry.kind == 'json':
            # jsonproc shares equal map names unless name_clone is set.
            if map_names.setdefault(entry.text, pt) != pt:
                raise SystemExit(f'{key}: inconsistent translations for shared map name {entry.text}')
            path = 'src/region_map.c'
            expr = f'gRegionMapEntries[{key.removesuffix(".name")}].name'
        groups.setdefault(path, []).append(f'    {{{expr}, (const u8[])_("{pt}")}},\n')

    # .global changes visibility only. The original labels, their contents
    # and the bytecode's slot-relative pointers stay exactly where they were.
    # An assembler directive must be in the object that defines the label.
    # mystery_gift.s includes its own scripts separately from event_scripts.s.
    exports = {'ptbr_labels.inc': [], 'ptbr_gift_labels.inc': []}
    for label in labels:
        gift = entries[label].file.startswith('data/scripts/gift_')
        exports['ptbr_gift_labels.inc' if gift else 'ptbr_labels.inc'].append(label)
    for name, symbols in exports.items():
        with (root / 'include/platform' / name).open('w', encoding='utf-8') as asm:
            for label in symbols:
                asm.write(f'\t.global {label}\n')

    declarations = []
    registry = []
    for path, rows in sorted(groups.items()):
        name = 'ptbr_' + path.replace('/', '_').replace('.', '_')
        if f'#include "platform/{name}.inc"' not in (root / path).read_text(encoding='utf-8'):
            raise SystemExit(f'{path}: add #include "platform/{name}.inc" after the definitions (patch 0153)')
        # Keep generated literals out of pretscan's C source inventory.
        with (root / f'include/platform/{name}.inc').open('w', encoding='utf-8') as table:
            table.write('#include "platform/language.h"\n')
            if path == 'src/strings.c':
                for label in labels:
                    table.write(f'extern const u8 {label}[];\n')
            table.write(f'const struct PortTranslation {name}[] = {{\n')
            table.writelines(rows)
            table.write('};\n')
        declarations.append(f'extern const struct PortTranslation {name}[{len(rows)}];\n')
        registry.append(f'    {{{name}, {len(rows)}}},\n')
    # Keep at least half the hash slots free even as the catalog grows.
    bits = (2 * len(translations) - 1).bit_length()
    with (root / 'include/platform/ptbr.inc').open('w', encoding='utf-8') as index:
        index.writelines(declarations)
        index.write(f'enum {{ HASH_BITS = {bits} }};\n')
        index.write('static const struct TranslationTable tables[] = {\n')
        index.writelines(registry)
        index.write('};\n')


if __name__ == '__main__':
    sys.exit(main())
