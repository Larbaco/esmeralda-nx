"""The translation catalog: translations/<lang>/*.tr and translations/waves.txt.

A catalog record, one per pret string, keyed as pretscan keys it:

    @ gText_Birch_AndYouAre
    < And you are?
    > E você é?

`<` lines hold the English text the translation was made from: they are
pret's text, split after each \\n, \\l and \\p like pret's `.string` lines, and
`extract.py fill` writes them from the tree, so a translator writes `@` and
`>` only. Consecutive lines of one kind are joined. `%` lines are options for
the fit checker (`% profile=battle`, `% var STR_VAR_1=60`). A line after `>`
or `<` is the text from the second character on, trailing spaces included.
`#` starts a comment, a blank line ends nothing. A record with no `>` line is
untranslated.

On a pret bump a record whose `<` text no longer equals the tree's is stale:
the applier refuses it (the English changed under the translation).
"""
from __future__ import annotations

import fnmatch
import re
from dataclasses import dataclass, field
from pathlib import Path

import pretscan


@dataclass
class Record:
    key: str
    en: str = ''
    pt: str = ''
    has_en: bool = False
    has_pt: bool = False
    opts: dict[str, str] = field(default_factory=dict)
    vars: dict[str, int] = field(default_factory=dict)
    file: str = ''
    line: int = 0


def parse_tr(path: Path) -> list[Record]:
    recs: list[Record] = []
    cur: Record | None = None
    for n, raw in enumerate(path.read_text(encoding='utf-8').split('\n'), 1):
        if raw.startswith('@ '):
            cur = Record(raw[2:].strip(), file=str(path), line=n)
            recs.append(cur)
        elif raw.startswith('<') or raw.startswith('>') or raw.startswith('%'):
            if cur is None:
                raise SystemExit(f'{path}:{n}: line before the first @ key')
            if raw[0] == '<':
                cur.en += raw[2:]
                cur.has_en = True
            elif raw[0] == '>':
                cur.pt += raw[2:]
                cur.has_pt = True
            else:
                body = raw[1:].strip()
                m = re.fullmatch(r'var\s+(\w+)=(\d+)', body)
                if m:
                    cur.vars[m.group(1)] = int(m.group(2))
                else:
                    k, _, v = body.partition('=')
                    cur.opts[k.strip()] = v.strip()
        elif raw.strip() == '' or raw.lstrip().startswith('#'):
            continue
        else:
            raise SystemExit(f'{path}:{n}: cannot read line: {raw[:60]!r}')
    return recs


def load(*paths: Path) -> dict[str, Record]:
    """The records of a catalog directory (every *.tr in it) or of single .tr
    files; several paths are merged. A key twice is an error."""
    out: dict[str, Record] = {}
    for path in paths:
        files = sorted(path.glob('*.tr')) if path.is_dir() else [path]
        for p in files:
            for r in parse_tr(p):
                if r.key in out:
                    o = out[r.key]
                    raise SystemExit(f'{p}:{r.line}: {r.key} is also at {o.file}:{o.line}')
                out[r.key] = r
    return out


_BREAKS = re.compile(r'(\\[nlp])')


def split_lines(text: str) -> list[str]:
    """pret's `.string` line boundaries: after each \\n, \\l and \\p."""
    parts, cur = [], ''
    for piece in re.split(r'(\\[nlp]|\{[^}]*\})', text):
        cur += piece
        if piece in ('\\n', '\\l', '\\p'):
            parts.append(cur)
            cur = ''
    if cur or not parts:
        parts.append(cur)
    return parts


def render(key: str, en: str, pt: str | None = None, extra: list[str] = ()) -> str:
    lines = [f'@ {key}', *extra]
    lines += [f'< {p}' for p in split_lines(en)]
    if pt is not None:
        lines += [f'> {p}' for p in split_lines(pt)]
    return '\n'.join(lines) + '\n'


def fill_file(path: Path, tree: dict[str, pretscan.Entry]) -> int:
    """Rewrites the `<` lines of every record from the tree. Returns the
    number of records whose English changed."""
    lines = path.read_text(encoding='utf-8').split('\n')
    out: list[str] = []
    changed = 0
    i = 0
    while i < len(lines):
        raw = lines[i]
        if not raw.startswith('@ '):
            out.append(raw)
            i += 1
            continue
        key = raw[2:].strip()
        j = i + 1
        block = []
        while j < len(lines) and not lines[j].startswith('@ ') and lines[j].strip() != '':
            block.append(lines[j])
            j += 1
        old_en = ''.join(l[2:] for l in block if l.startswith('<'))
        keep = [l for l in block if not l.startswith('<')]
        e = tree.get(key)
        if e is None:
            out.append(raw)
            out += block
        else:
            if old_en != e.text:
                changed += 1
            opts = [l for l in keep if l.startswith('%') or l.startswith('#')]
            pts = [l for l in keep if not (l.startswith('%') or l.startswith('#'))]
            out.append(raw)
            out += opts
            out += [f'< {p}' for p in split_lines(e.text)]
            out += pts
        i = j
    path.write_text('\n'.join(out), encoding='utf-8')
    return changed


# ---------------------------------------------------------------------------
# Waves: translations/waves.txt
# ---------------------------------------------------------------------------
#   wave <n> <name...>
#   <n> file|key <glob>                   a wave's strings, first match wins
#   keep|skip <n> file|key <glob>         text that needs no translation, or no text
#   slice file|key <glob>                 what the playable slice needs


@dataclass
class Waves:
    names: dict[int, str]
    rules: list[tuple[str, int, str, str]]    # (action, wave, field, glob)
    slice_rules: list[tuple[str, str]]
    slice_keys: set = field(default_factory=set)

    def classify(self, e: pretscan.Entry) -> tuple[int, str]:
        """(wave, status) with status text | keep | skip."""
        if is_not_text(e.text):
            return (0, 'skip')
        for action, wave, fld, glob in self.rules:
            target = e.file if fld == 'file' else e.key
            if fnmatch.fnmatchcase(target, glob):
                return (wave, 'keep' if action == 'keep' else 'skip' if action == 'skip' else 'text')
        return (max(self.names), 'text')

    def in_slice(self, e: pretscan.Entry) -> bool:
        if e.key in self.slice_keys:
            return True
        for fld, glob in self.slice_rules:
            target = e.file if fld == 'file' else e.key
            if fnmatch.fnmatchcase(target, glob):
                return True
        return False


_JP = re.compile(r'[　-ヿ＀-￯一-鿿]')
_LETTER = re.compile(r'[^\W\d_]')


def is_not_text(text: str) -> bool:
    """Japanese text, or nothing a reader would read: empty, digits, dashes."""
    if _JP.search(text):
        return True
    return not _LETTER.search(pretscan.visible_text(text))


def load_waves(path: Path) -> Waves:
    names: dict[int, str] = {}
    rules: list[tuple[str, int, str, str]] = []
    slice_rules: list[tuple[str, str]] = []
    slice_catalogs: list[str] = []
    for n, raw in enumerate(path.read_text(encoding='utf-8').split('\n'), 1):
        line = raw.split('#', 1)[0].strip()
        if not line:
            continue
        w = line.split()
        if w[0] == 'wave':
            names[int(w[1])] = ' '.join(w[2:])
        elif w[0] == 'slice' and w[1] == 'catalog':
            slice_catalogs.append(w[2])
        elif w[0] == 'slice':
            slice_rules.append((w[1], w[2]))
        elif w[0] in ('keep', 'skip'):
            rules.append((w[0], int(w[1]), w[2], w[3]))
        elif w[0].isdigit():
            rules.append(('text', int(w[0]), w[1], w[2]))
        else:
            raise SystemExit(f'{path}:{n}: cannot read rule: {raw}')
    keys: set = set()
    for name in slice_catalogs:
        f = path.parent / 'pt-BR' / name
        if f.exists():
            keys |= {r.key for r in parse_tr(f)}
    return Waves(names, rules, slice_rules, keys)
