#!/usr/bin/env python3
"""Fit checker: measures each translated string with the game's real glyph
widths against the window it is printed in, and fails on overflow.

  fit.py [--pret DIR] [--catalog DIR] [--english] [--slice] [-v]

DIR is a patched pret build copy (build/dev/pret): the patched charmap and
`src/fonts.c` carry the glyphs the translation adds. Every catalog record with
a `>` text is checked against its profile (translations/fit-profiles.txt):
  - a character the charmap cannot print;
  - a placeholder {CODE} the English has and the translation lacks, or the
    reverse;
  - a line wider than the window, with each placeholder at the width its
    profile or the record's `% var NAME=dots` gives it;
  - more lines on a page than the window shows, or a \\n where the window
    must scroll with \\l;
  - more characters than a name's array holds (profile `maxchars`).
`--english` checks pret's own text the same way: it shows the profiles are
the game's (the English text must pass them).
Exit status 1 when anything fails; 2 for an error in the inputs.
"""
from __future__ import annotations

import argparse
import fnmatch
import re
import sys
from dataclasses import dataclass, field
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import catalog  # noqa: E402
import pretscan  # noqa: E402
import textlib  # noqa: E402

ROOT = HERE.parent.parent
PROFILES = ROOT / 'translations' / 'fit-profiles.txt'


@dataclass
class Profile:
    name: str
    font: str = 'normal'
    width: int = 208
    lines: int = 0           # lines a page shows; 0: not limited
    scroll: bool = False     # lines past `lines` scroll in with \l
    maxchars: int = 0        # visible characters, 0: not limited
    vars: dict[str, int] = field(default_factory=dict)


def load_profiles(path: Path):
    profiles: dict[str, Profile] = {}
    rules: list[tuple[str, str, str]] = []
    VAR_RULES.clear()
    for n, raw in enumerate(path.read_text(encoding='utf-8').split('\n'), 1):
        line = raw.split('#', 1)[0].strip()
        if not line:
            continue
        w = line.split()
        if w[0] == 'profile':
            p = Profile(w[1])
            for kv in w[2:]:
                k, _, v = kv.partition('=')
                if k == 'font':
                    p.font = v
                elif k in ('width', 'lines', 'maxchars'):
                    setattr(p, k, int(v))
                elif k == 'scroll':
                    p.scroll = v in ('1', 'yes')
                elif k.startswith('var:'):
                    p.vars[k[4:]] = int(v)
                else:
                    raise SystemExit(f'{path}:{n}: unknown profile field {k}')
            profiles[p.name] = p
        elif w[0] == 'var' and len(w) >= 4:       # var file|key <glob> NAME=dots ...
            VAR_RULES.append((w[1], w[2], {kv.split('=')[0]: int(kv.split('=')[1]) for kv in w[3:]}))
        elif w[0] == 'use' and len(w) == 4:
            rules.append((w[2], w[3], w[1]))        # use <profile> file|key <glob>
        else:
            raise SystemExit(f'{path}:{n}: cannot read: {raw}')
    for _, _, name in rules:
        if name not in profiles:
            raise SystemExit(f'{path}: rule names unknown profile {name}')
    return profiles, rules


VAR_RULES: list[tuple[str, str, dict[str, int]]] = []


def vars_for(e: pretscan.Entry) -> dict[str, int]:
    """Widths the profiles file gives a string's placeholders."""
    out: dict[str, int] = {}
    for fld, glob, v in VAR_RULES:
        if fnmatch.fnmatchcase(e.file if fld == 'file' else e.key, glob):
            out.update(v)
    return out


def profile_for(profiles, rules, e: pretscan.Entry) -> Profile | None:
    for fld, glob, name in rules:
        target = e.file if fld == 'file' else e.key
        if fnmatch.fnmatchcase(target, glob):
            return profiles[name]
    return None


def check_text(text: str, prof: Profile, cm, wd, vars_: dict[str, int]) -> list[str]:
    problems: list[str] = []
    allv = dict(prof.vars)
    allv.update(vars_)
    lay = textlib.layout(text, prof.font, cm, wd, allv)
    for ch in lay.bad_chars:
        problems.append(f'no glyph for {ch!r} (U+{ord(ch):04X})')
    page_line = 0
    n_breaks_on_page = 0
    for i, ln in enumerate(lay.lines):
        if ln.width > prof.width:
            problems.append(f'line {i + 1} is {ln.width} dots, the window holds {prof.width}: '
                            f'"{ln.text}"')
        if prof.lines:
            if ln.end == 'n':
                if prof.scroll and page_line >= prof.lines - 1:
                    problems.append(f'line {i + 1} ends in \\n but the window shows {prof.lines} '
                                    f'lines: the next one must scroll in with \\l')
                page_line += 1
            elif ln.end == 'l':
                page_line += 1
            elif ln.end == 'p':
                page_line = 0
            if not prof.scroll and ln.end in ('n', 'l') and page_line >= prof.lines:
                problems.append(f'line {i + 2} does not fit: the window shows {prof.lines} line(s)')
    if prof.maxchars:
        n = len(re.sub(r'\{[^}]*\}', '#', re.sub(r'\\.', '', text)))
        if n > prof.maxchars:
            problems.append(f'{n} characters, at most {prof.maxchars}')
    return problems


def find_pret(arg: str | None) -> Path:
    if arg:
        return Path(arg)
    for d in ('build/ptbr/pret', 'build/dev/pret'):
        if (ROOT / d / 'charmap.txt').exists():
            return ROOT / d
    raise SystemExit('fit.py: no patched pret build copy; configure a build or pass --pret')


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--pret')
    ap.add_argument('--catalog', action='append', default=None,
                    help='a catalog directory or .tr file; repeat to add more (default: translations/pt-BR)')
    ap.add_argument('--profiles', default=str(PROFILES))
    ap.add_argument('--waves', default=str(ROOT / 'translations' / 'waves.txt'))
    ap.add_argument('--english', action='store_true', help='check pret\'s English instead of the catalog')
    ap.add_argument('--slice', action='store_true',
                    help='require a profile and a translation for every slice string '
                         '(with --english: check only the slice\'s English)')
    ap.add_argument('--lint-width', action='store_true',
                    help='for strings with no window profile, list those whose widest line is more than '
                         '30%% (and 12 dots) wider than the English line: a hint for windows nobody sized')
    ap.add_argument('-v', '--verbose', action='store_true')
    ap.add_argument('--only', help='key glob')
    a = ap.parse_args()

    pret = find_pret(a.pret)
    cm = textlib.Charmap(pret / 'charmap.txt')
    wd = textlib.Widths(pret / 'src' / 'fonts.c')
    profiles, rules = load_profiles(Path(a.profiles))
    waves = catalog.load_waves(Path(a.waves))
    tree = pretscan.scan(pret)
    pretscan.check_unique(tree)
    by_key = {e.key: e for e in tree}
    recs = catalog.load(*[Path(c) for c in (a.catalog or [ROOT / 'translations' / 'pt-BR'])])

    # A foreign POKéMON's name is written with a prefix ("Wild ", "Selvagem "): the
    # widest prefix and a name of ten letters is what a {B_..._NAME_WITH_PREFIX} takes.
    def prefix_width(key: str) -> int:
        rec = None if a.english else recs.get(key)
        text = rec.pt if rec is not None and rec.has_pt else by_key[key].text
        return textlib.layout(text, 'normal', cm, wd).lines[0].width
    prefixed = 60 + max(prefix_width('src/battle_message.c:sText_WildPkmnPrefix'),
                        prefix_width('src/battle_message.c:sText_FoePkmnPrefix'))
    for prof in profiles.values():
        if prof.name.startswith('battle'):
            prof.vars.setdefault('__PREFIXED__', prefixed)

    failures = 0
    checked = 0
    unprofiled = []

    if a.english:
        for e in tree:
            if a.only and not fnmatch.fnmatchcase(e.key, a.only):
                continue
            prof = profile_for(profiles, rules, e)
            if prof is None or waves.classify(e)[1] != 'text':
                continue
            if a.slice and not waves.in_slice(e):
                continue
            checked += 1
            for p in check_text(e.text, prof, cm, wd, vars_for(e)):
                failures += 1
                print(f'{e.key} [{prof.name}]: {p}')
        print(f'fit (English): {checked} string(s) checked, {failures} problem(s)')
        return 1 if failures else 0

    for key, r in recs.items():
        if a.only and not fnmatch.fnmatchcase(key, a.only):
            continue
        e = by_key.get(key)
        if e is None:
            print(f'{r.file}:{r.line}: {key}: not in the pret tree (stale)')
            failures += 1
            continue
        if not r.has_pt:
            continue
        if r.has_en and r.en != e.text:
            print(f'{r.file}:{r.line}: {key}: the English changed since this was translated (stale)')
            failures += 1
            continue
        problems = []
        if textlib.placeholders(r.pt) != textlib.placeholders(e.text) and r.opts.get('placeholders') != 'any':
            problems.append(f'placeholders differ: English {textlib.placeholders(e.text)} '
                            f'translation {textlib.placeholders(r.pt)}')
        prof = profile_for(profiles, rules, e)
        if prof is None:
            unprofiled.append(key)
            if a.lint_width:
                en_w = max((ln.width for ln in textlib.layout(e.text, 'normal', cm, wd, {**vars_for(e), **r.vars}).lines), default=0)
                pt_w = max((ln.width for ln in textlib.layout(r.pt, 'normal', cm, wd, {**vars_for(e), **r.vars}).lines), default=0)
                if pt_w > en_w * 1.3 + 12:
                    print(f'{r.file}:{r.line}: {key}: wider than the English: {pt_w} dots against {en_w}')
        else:
            checked += 1
            if r.opts.get('profile'):
                prof = profiles[r.opts['profile']]
            problems += check_text(r.pt, prof, cm, wd, {**vars_for(e), **r.vars})
        for p in problems:
            failures += 1
            print(f'{r.file}:{r.line}: {key}: {p}')
    if a.slice:
        for e in tree:
            if waves.classify(e)[1] == 'text' and waves.in_slice(e):
                r = recs.get(e.key)
                if r is None or not r.has_pt:
                    print(f'slice string not translated: {e.key}')
                    failures += 1
                if profile_for(profiles, rules, e) is None:
                    print(f'slice string has no fit profile: {e.key}')
                    failures += 1
    translated = sum(1 for r in recs.values() if r.has_pt)
    print(f'fit: {translated} translated string(s), {checked} against a window profile, '
          f'{len(unprofiled)} without a profile, {failures} problem(s)')
    if a.verbose:
        for k in unprofiled:
            print(f'  no profile: {k}')
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
