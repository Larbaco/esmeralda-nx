#!/usr/bin/env python3
"""Extractor: pulls every string out of a pret tree, each with its key.

  extract.py inventory [--pret DIR] [--markdown]   strings and words per source kind and wave
  extract.py dump [--pret DIR] [-o FILE]           every string as JSON (key, file, text)
  extract.py todo [--pret DIR] SELECTOR...         records to translate, in catalog syntax
  extract.py show SELECTOR...                      one line per string: key :: text, to read
  extract.py fill CATALOG.tr...                    rewrite the `<` lines from the tree

SELECTOR: `wave=N`, `slice`, `file=GLOB`, `key=GLOB`, `keys=A,B,..` or
`keys=@FILE` (names split by blanks or commas), `all` (also translated ones); a string must match every selector. `--catalog DIR` leaves out
the strings the catalog already translates unless `all` is given.
"""
from __future__ import annotations

import argparse
import collections
import fnmatch
import json
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import catalog  # noqa: E402
import pretscan  # noqa: E402

ROOT = HERE.parent.parent
DEFAULT_PRET = ROOT / 'third_party' / 'pokeemerald'
DEFAULT_WAVES = ROOT / 'translations' / 'waves.txt'

# Source kinds for the inventory, first match wins: (label, file globs).
KINDS = [
    ('Map scripts (data/maps/*/scripts.inc)', ['data/maps/*']),
    ('Common scripts (data/scripts, data/event_scripts.s)', ['data/scripts/*', 'data/event_scripts.s']),
    ('Trainer and NPC speech (data/text/trainers.inc, match_call.inc, apprentice.inc)',
     ['data/text/trainers.inc', 'data/text/match_call.inc', 'data/text/apprentice.inc']),
    ('Other data/text/*.inc (intro, TV, contest, tent, berries...)', ['data/text/*']),
    ('UI strings (src/strings.c)', ['src/strings.c']),
    ('Battle messages (src/battle_message.c, battle_main.c)', ['src/battle_message.c', 'src/battle_main.c']),
    ('Item names and descriptions', ['src/data/items.h', 'src/data/text/item_descriptions.h']),
    ('Move names and descriptions', ['src/data/text/move_names.h', 'src/data/text/move_descriptions.h',
                                      'src/data/contest_moves.h']),
    ('Ability, nature and ribbon text', ['src/data/text/abilities.h', 'src/data/text/nature_names.h',
                                         'src/data/text/ribbon_descriptions.h',
                                         'src/data/text/gift_ribbon_descriptions.h']),
    ('Pokedex entries and categories', ['src/data/pokemon/*']),
    ('Species names', ['src/data/text/species_names.h']),
    ('Trainer names and classes', ['src/data/trainers.h', 'src/data/text/trainer_class_names.h',
                                   'src/data/battle_frontier/*', 'src/data/contest_opponents.h']),
    ('Easy Chat words', ['src/data/easy_chat/*']),
    ('Match Call, union room, trade, credits, decorations',
     ['src/data/text/match_call_messages.h', 'src/data/union_room.h', 'src/data/trade.h',
      'src/data/credits.h', 'src/data/decoration/*']),
    ('Place names (region_map_sections.json)', ['src/data/region_map/*']),
    ('Hard-coded strings in other src/*.c and src/data/*', ['src/*']),
]


def kind_of(e: pretscan.Entry) -> str:
    for label, globs in KINDS:
        if any(fnmatch.fnmatchcase(e.file, g) for g in globs):
            return label
    return 'Other'


def load_all(pret: Path):
    entries = pretscan.scan(pret)
    pretscan.check_unique(entries)
    return entries


def cmd_inventory(a) -> None:
    waves = catalog.load_waves(Path(a.waves))
    entries = load_all(Path(a.pret))
    by_kind = collections.OrderedDict((label, [0, 0, 0, 0]) for label, _ in KINDS)
    by_wave: dict[int, list[int]] = collections.defaultdict(lambda: [0, 0])
    skipped = [0, 0, 0]       # not text: japanese, no letters
    keep = [0, 0]
    for e in entries:
        wave, status = waves.classify(e)
        k = kind_of(e)
        row = by_kind.setdefault(k, [0, 0, 0, 0])
        if status == 'skip':
            skipped[0] += 1
            skipped[1] += e.words
            if pretscan.re.search(r'[　-ヿ＀-￯]', e.text):
                skipped[2] += 1
            continue
        if status == 'keep':
            keep[0] += 1
            keep[1] += e.words
            row[2] += 1
            row[3] += e.words
            continue
        row[0] += 1
        row[1] += e.words
        by_wave[wave][0] += 1
        by_wave[wave][1] += e.words
    out = []
    pipe = a.markdown
    def line(*cols):
        out.append(('| ' + ' | '.join(str(c) for c in cols) + ' |') if pipe else '  '.join(str(c) for c in cols))
    line('Source kind', 'strings', 'words', 'kept as is (strings/words)')
    if pipe:
        out.append('|---|---:|---:|---:|')
    tot = [0, 0, 0, 0]
    for label, (n, w, kn, kw) in by_kind.items():
        if n == 0 and kn == 0:
            continue
        line(label, f'{n:,}', f'{w:,}', f'{kn:,} / {kw:,}' if kn else '')
        tot = [tot[0] + n, tot[1] + w, tot[2] + kn, tot[3] + kw]
    line('**Total to translate**' if pipe else 'TOTAL', f'{tot[0]:,}', f'{tot[1]:,}', f'{tot[2]:,} / {tot[3]:,}')
    out.append('')
    line('Wave', 'strings', 'words', 'share of words')
    if pipe:
        out.append('|---|---:|---:|---:|')
    for w in sorted(waves.names):
        n, words = by_wave[w]
        line(f'{w}: {waves.names[w]}', f'{n:,}', f'{words:,}', f'{100 * words / max(tot[1], 1):.1f}%')
    out.append('')
    out.append(f'Not text, skipped: {skipped[0]:,} strings ({skipped[2]} Japanese-only)')
    out.append(f'All strings found: {len(entries):,} '
               f'(.inc {sum(e.kind == "inc" for e in entries):,}, '
               f'C {sum(e.kind == "c" for e in entries):,}, '
               f'json {sum(e.kind == "json" for e in entries):,})')
    print('\n'.join(out))


def cmd_dump(a) -> None:
    entries = load_all(Path(a.pret))
    text = pretscan.dump_json(entries)
    if a.o:
        Path(a.o).write_text(text + '\n', encoding='utf-8')
    else:
        print(text)


def selected(a, waves: catalog.Waves, e: pretscan.Entry) -> bool:
    for s in a.selector:
        if s == 'all':
            continue
        if s == 'slice':
            if not waves.in_slice(e):
                return False
        elif s.startswith('wave='):
            wave, status = waves.classify(e)
            if status != 'text' or wave != int(s[5:]):
                return False
        elif s.startswith('file='):
            if not fnmatch.fnmatchcase(e.file, s[5:]):
                return False
        elif s.startswith('key='):
            if not fnmatch.fnmatchcase(e.key, s[4:]):
                return False
        elif s.startswith('keys='):
            names = s[5:]
            if names.startswith('@'):
                names = Path(names[1:]).read_text(encoding='utf-8')
            if e.key not in set(re.split(r'[\s,]+', names)):
                return False
        else:
            raise SystemExit(f'unknown selector {s!r}')
    wave, status = waves.classify(e)
    return status == 'text'


def cmd_todo(a) -> None:
    waves = catalog.load_waves(Path(a.waves))
    entries = load_all(Path(a.pret))
    done = catalog.load(*[Path(c) for c in a.catalog if Path(c).exists()])
    n = 0
    for e in entries:
        if not selected(a, waves, e):
            continue
        if 'all' not in a.selector and e.key in done and done[e.key].has_pt:
            continue
        sys.stdout.write(catalog.render(e.key, e.text) + '\n')
        n += 1
    print(f'# {n} string(s)', file=sys.stderr)


def cmd_show(a) -> None:
    waves = catalog.load_waves(Path(a.waves))
    entries = load_all(Path(a.pret))
    done = catalog.load(*[Path(c) for c in a.catalog if Path(c).exists()])
    for e in entries:
        if not selected(a, waves, e):
            continue
        if 'all' not in a.selector and e.key in done and done[e.key].has_pt:
            continue
        print(f'{e.key} :: {e.text}')


def cmd_fill(a) -> None:
    tree = {e.key: e for e in load_all(Path(a.pret))}
    for p in a.files:
        changed = catalog.fill_file(Path(p), tree)
        print(f'{p}: {changed} record(s) with new English')


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--pret', default=str(DEFAULT_PRET), help='a pret tree (default: the pinned submodule)')
    ap.add_argument('--waves', default=str(DEFAULT_WAVES))
    sub = ap.add_subparsers(dest='cmd', required=True)
    p = sub.add_parser('inventory')
    p.add_argument('--markdown', action='store_true')
    p.set_defaults(fn=cmd_inventory)
    p = sub.add_parser('dump')
    p.add_argument('-o')
    p.set_defaults(fn=cmd_dump)
    p = sub.add_parser('todo')
    p.add_argument('--catalog', action='append', default=None,
                   help='a catalog directory or .tr file; repeat to add more '
                        '(default: translations/pt-BR)')
    p.add_argument('selector', nargs='+')
    p.set_defaults(fn=cmd_todo)
    p = sub.add_parser('show')
    p.add_argument('--catalog', action='append', default=None,
                   help='a catalog directory or .tr file; repeat to add more '
                        '(default: translations/pt-BR)')
    p.add_argument('selector', nargs='+')
    p.set_defaults(fn=cmd_show)
    p = sub.add_parser('fill')
    p.add_argument('files', nargs='+')
    p.set_defaults(fn=cmd_fill)
    a = ap.parse_args()
    if getattr(a, 'catalog', 1) is None:
        a.catalog = [str(ROOT / 'translations' / 'pt-BR')]
    a.fn(a)


if __name__ == '__main__':
    main()
