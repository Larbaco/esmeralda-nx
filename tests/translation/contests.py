#!/usr/bin/env python3
"""Check the second font and the assembled captions used by contests."""
from itertools import product
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools/translation'))
import catalog  # noqa: E402
import fit  # noqa: E402
import textlib  # noqa: E402


def main(pret):
    records = catalog.load(ROOT / 'translations/pt-BR')
    cm = textlib.Charmap(pret / 'charmap.txt')
    wd = textlib.Widths(pret / 'src/fonts.c')
    profiles, _ = fit.load_profiles(fit.PROFILES)

    def check(key, text, profile, **variables):
        problems = fit.check_text(text, profile, cm, wd, variables)
        if problems:
            sys.exit(f'{key}: {text}: {problems}')

    # menu_specialized.c uses a 16-tile window with a narrower font.
    # The normal 18-tile version in contest.c is checked by fit.py.
    tables = (pret / 'src/data/contest_text_tables.h').read_text()
    effects = tables.split('gContestEffectDescriptionPointers[] =', 1)[1].split('};', 1)[0]
    keys = re.findall(r'=\s*(gText_\w+)', effects)
    assert len(keys) == 48
    narrow = fit.Profile('relearner', font='narrow', width=128, lines=2)
    for key in keys:
        check(key, records[key].pt, narrow)

    # PrintContestPaintingCaption joins BufferContestName and the rank.
    # Keep the nicknames and trainer names at their maximum widths.
    caption = 'gContestHallPaintingCaption'
    categories = ['Coolness', 'Beauty', 'Cuteness', 'Smartness', 'Toughness']
    ranks = ['RankNormal', 'RankSuper', 'RankHyper', 'RankMaster', 'Link']
    for category, rank in product(categories, ranks):
        title = records[f'gText_{category}Contest'].pt + ' ' + records[f'gContest{rank}'].pt
        text = records[caption].pt.replace('{STR_VAR_1}', title)
        check(caption, text, profiles['contest_painting'], STR_VAR_2=48, STR_VAR_3=60)

    # Usually the crowd reacts to the category. The two moves with the
    # universal excitement effect can supply the move name instead.
    reactions = [records[f'gText_Contest_{name}'].pt for name in categories]
    moves = (pret / 'src/data/contest_moves.h').read_text()
    overrides = re.findall(r'\[(MOVE_\w+)\]\s*=\s*\{\s*\.effect\s*=\s*'
                           r'CONTEST_EFFECT_EXCITE_AUDIENCE_IN_ANY_CONTEST,', moves)
    assert set(overrides) == {'MOVE_RETURN', 'MOVE_FRUSTRATION'}
    reactions.extend(records[f'gMoveNames[{m}]'].pt for m in overrides)
    messages = ['WentOverGreat', 'DidntGoOverWell', 'GotTheCrowdGoing']
    for suffix, value in product(messages, reactions):
        key = 'gText_MonsX' + suffix
        text = records[key].pt.replace('{STR_VAR_3}', value)
        check(key, text, profiles['contest_appeal'], STR_VAR_1=60)
    print(f'contests: {len(keys)} narrow descriptions, {len(categories) * len(ranks)} captions, '
          f'{len(messages) * len(reactions)} crowd reactions fit')


if __name__ == '__main__':
    main(Path(sys.argv[1]))
