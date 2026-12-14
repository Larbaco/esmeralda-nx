#!/usr/bin/env python3
"""Reads a text trace (trace_text.py) and says which printed strings a catalog
translates.

  trace-report.py TRACE.tsv [--catalog DIR] [--pret DIR] [--keys]

Every source string the run printed is a pret symbol; it is matched to the
catalog by key (`sText_X` in a static is `src/file.c:sText_X`). `--keys` prints
the untranslated keys, one per line (for `extract.py show keys=@FILE`).
Strings printed out of an array (`gMoveNames+39`) have an offset and no key
of their own: they are listed apart, with the text that was printed.
"""
from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import catalog  # noqa: E402
import extract  # noqa: E402
import pretscan  # noqa: E402

ROOT = HERE.parent.parent
BUFFERS = ('gStringVar', 'gDisplayedString', 'gBattleTextBuff', 'sTextBuf', 'gSharedMem', 'gStringVar4')


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument('trace')
    ap.add_argument('--catalog', default=str(ROOT / 'translations' / 'pt-BR'))
    ap.add_argument('--pret', default=str(ROOT / 'third_party' / 'pokeemerald'))
    ap.add_argument('--waves', default=str(ROOT / 'translations' / 'waves.txt'))
    ap.add_argument('--keys', action='store_true')
    a = ap.parse_args()
    tree = pretscan.scan(a.pret)
    by_key = {e.key: e for e in tree}
    by_symbol: dict[str, list[pretscan.Entry]] = {}
    for e in tree:
        by_symbol.setdefault(e.key.split(':')[-1], []).append(e)
    recs = catalog.load(Path(a.catalog))
    waves = catalog.load_waves(Path(a.waves))
    seen: dict[str, str] = {}
    arrays: dict[str, str] = {}
    for line in Path(a.trace).read_text(encoding='utf-8').split('\n'):
        p = line.split('\t')
        if len(p) < 3 or p[0] not in ('expand', 'battle', 'print'):
            continue
        sym, text = p[1], p[2]
        if sym.startswith(BUFFERS) or sym == '?':
            continue
        if '+' in sym:
            arrays.setdefault(sym, text)
            continue
        seen.setdefault(sym, text)
    done, todo, unknown = [], [], []
    for sym, text in seen.items():
        es = by_symbol.get(sym)
        if not es:
            unknown.append((sym, text))
            continue
        for e in es[:1]:
            wave, status = waves.classify(e)
            r = recs.get(e.key)
            if status in ('keep', 'skip') or (r and r.has_pt):
                done.append(e.key)
            else:
                todo.append((e.key, e.text))
    if a.keys:
        print('\n'.join(k for k, _ in todo))
        return 0
    print(f'{len(seen)} source strings printed: {len(done)} translated, {len(todo)} not, {len(unknown)} not in pret text')
    for k, t in todo:
        print(f'  TODO {k} :: {t[:90]}')
    for s, t in unknown:
        print(f'  ?    {s} :: {t[:90]}')
    print(f'{len(arrays)} strings printed out of arrays:')
    for s, t in arrays.items():
        print(f'  {s} :: {t[:60]}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
