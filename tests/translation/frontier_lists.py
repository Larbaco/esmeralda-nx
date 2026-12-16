#!/usr/bin/env python3
"""Check each possible caught-species list in translated admission messages."""
from itertools import combinations
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools/translation'))
import catalog  # noqa: E402
import fit  # noqa: E402
import pretscan  # noqa: E402
import textlib  # noqa: E402


def species_lists(pret, records):
    src = (pret / 'src/frontier_util.c').read_text()
    table = src.split('const u16 gFrontierBannedSpecies[] =', 1)[1].split('};', 1)[0]
    names = 'src/data/text/species_names.h'
    species = {e.key: e.text for e in pretscan.scan_c(pret / names, names)}
    banned = [species[f'gSpeciesNames[{s}]'] for s in re.findall(r'SPECIES_\w+', table)]
    assert len(banned) == 10

    # AppendCaughtBannedMonSpeciesName starts a new line before the second
    # name, then scrolls before each subsequent even-numbered name.
    yield ' ' + records['gText_Are'].pt
    for count in range(1, len(banned) + 1):
        for caught in combinations(banned, count):
            text = ''
            for i, name in enumerate(caught, 1):
                text += records['gText_SpaceAndSpace'].pt if i == count else ', '
                if i % 2 == 0:
                    text += r'\n' if i == 2 else r'\l'
                text += name
            yield text + (r'\l' if count % 2 else ' ') + records['gText_Are2'].pt


def main(pret):
    records = catalog.load(ROOT / 'translations/pt-BR')
    cm = textlib.Charmap(pret / 'charmap.txt')
    wd = textlib.Widths(pret / 'src/fonts.c')
    profiles, _ = fit.load_profiles(fit.PROFILES)
    # Check only the page containing the list. Other pages may use different
    # variables, and the ordinary fit pass already checks them.
    pages = {}
    for key, rec in records.items():
        if 'EGGS{STR_VAR_1}' in rec.en:
            page, = (p for p in rec.pt.split(r'\p') if '{STR_VAR_1}' in p)
            pages.setdefault(page, key)
    assert pages, 'missing ineligibility messages'
    variants = list(species_lists(pret, records))
    for page, key in pages.items():
        for value in variants:
            expanded = page.replace('{STR_VAR_1}', value)
            problems = fit.check_text(expanded, profiles['field'], cm, wd, {})
            if problems:
                sys.exit(f'{key}: {expanded}: {problems}')
    print(f'frontier: {len(variants)} lists fit each of {len(pages)} distinct pages')


if __name__ == '__main__':
    main(Path(sys.argv[1]))
