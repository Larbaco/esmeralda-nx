#!/usr/bin/env python3
"""Coverage report: the share of the game's text a catalog translates, per wave.

  coverage.py [--catalog DIR|FILE]... [--pret DIR] [--markdown]

A string counts once it has a `>` text in the catalog or is kept as pret has
it (`keep` in translations/waves.txt). Words are counted without escapes and
{CODES}. The slice row is the strings the playable slice needs
(`slice` rules in waves.txt); every one must be translated and fit-checked.
"""
from __future__ import annotations

import argparse
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import catalog  # noqa: E402
import fit  # noqa: E402
import pretscan  # noqa: E402

ROOT = HERE.parent.parent


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--pret', default=str(ROOT / 'third_party' / 'pokeemerald'))
    ap.add_argument('--catalog', action='append', default=None,
                    help='a catalog directory or .tr file; repeat to add more (default: translations/pt-BR)')
    ap.add_argument('--waves', default=str(ROOT / 'translations' / 'waves.txt'))
    ap.add_argument('--profiles', default=str(fit.PROFILES))
    ap.add_argument('--markdown', action='store_true')
    a = ap.parse_args()
    waves = catalog.load_waves(Path(a.waves))
    tree = pretscan.scan(a.pret)
    pretscan.check_unique(tree)
    recs = catalog.load(*[Path(c) for c in (a.catalog or [ROOT / 'translations' / 'pt-BR'])])
    profiles, rules = fit.load_profiles(Path(a.profiles))
    rows: dict[str, list[int]] = {}      # label -> [strings, done, words, done words, profiled]

    def bump(label, e, done, prof):
        r = rows.setdefault(label, [0, 0, 0, 0, 0])
        r[0] += 1
        r[2] += e.words
        if done:
            r[1] += 1
            r[3] += e.words
        if prof:
            r[4] += 1

    for e in tree:
        wave, status = waves.classify(e)
        if status == 'skip':
            continue
        rec = recs.get(e.key)
        done = status == 'keep' or (rec is not None and rec.has_pt)
        prof = fit.profile_for(profiles, rules, e) is not None
        bump(f'{wave}: {waves.names[wave]}', e, done, prof)
        if waves.in_slice(e):
            bump('slice (playable first hour)', e, done, prof)
    sep = ' | ' if a.markdown else '  '
    def line(*c):
        print(('| ' + ' | '.join(map(str, c)) + ' |') if a.markdown else sep.join(map(str, c)))
    line('Wave', 'strings done', 'words done', 'share of words', 'with a fit profile')
    if a.markdown:
        print('|---|---:|---:|---:|---:|')
    total = [0, 0, 0, 0]
    for label in sorted(rows, key=lambda s: (s.startswith('slice'), s)):
        n, d, w, dw, pr = rows[label]
        line(label, f'{d:,} / {n:,}', f'{dw:,} / {w:,}', f'{100 * dw / max(w, 1):.1f}%', f'{pr:,}')
        if not label.startswith('slice'):
            total = [total[0] + n, total[1] + d, total[2] + w, total[3] + dw]
    line('all waves', f'{total[1]:,} / {total[0]:,}', f'{total[3]:,} / {total[2]:,}',
         f'{100 * total[3] / max(total[2], 1):.1f}%', '')
    stale = [k for k in recs if k not in {e.key for e in tree}]
    if stale:
        print(f'{len(stale)} catalog record(s) name a key the tree no longer has, first: {stale[0]}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
