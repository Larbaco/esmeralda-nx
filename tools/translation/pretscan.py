"""Finds every translatable string in a pret tree, each with a stable key.

The one place that knows where pret keeps text. The extractor, the applier,
the fit checker and the coverage report all read pret through scan().

Sources (docs/TRANSLATION.md, "Inventory"):
  inc    data/**/*.inc and *.s: a label followed by one or more `.string`
         lines. Key: the label (labels are unique: every file is .included
         into one assembly unit).
  c      `_("...")` in src/**/*.c and *.h, adjacent literals joined. Key:
         the declaration's symbol and the path inside its initializer, for
         example `gItems[ITEM_MASTER_BALL].name`; `src/file.c:` in front for
         a static, so a global keeps its key when pret moves it.
  json   `"name"` of src/data/region_map/region_map_sections.json (jsonproc
         turns it into `_("...")`). Key: `MAPSEC_X.name`.

An Entry's `text` is the source text between the quotes with pret's escapes
untouched (`\\n`, `\\p`, `{PLAYER}`), without the end-of-string `$` of a
`.string` block (`eos` says it was there). A catalog replaces that text.
"""
from __future__ import annotations

import json
import re
from dataclasses import dataclass, field
from pathlib import Path

# ---------------------------------------------------------------------------
# Entries
# ---------------------------------------------------------------------------


@dataclass
class Entry:
    key: str
    kind: str          # inc | c | json
    file: str          # relative to the pret root
    start: int         # character span of what a replacement overwrites
    end: int
    text: str
    eos: bool = False  # inc: the block ended with `$`
    line: int = 0

    @property
    def words(self) -> int:
        return count_words(self.text)


# Escapes and control codes that are not words.
_TOKEN = re.compile(r'\\.|\{[^}]*\}')


def visible_text(text: str) -> str:
    """The text with escapes and {CODES} replaced by a space."""
    return _TOKEN.sub(' ', text)


def count_words(text: str) -> int:
    return len(re.findall(r"[^\W_][\w'’\-]*", visible_text(text)))


# ---------------------------------------------------------------------------
# .inc / .s
# ---------------------------------------------------------------------------

_LABEL = re.compile(r'^([A-Za-z_]\w*)::?\s*(?:@.*)?$')
_STRING_LINE = re.compile(r'^[ \t]*\.string[ \t]+"((?:[^"\\]|\\.)*)"[ \t]*(?:@.*)?$')


def scan_inc(path: Path, rel: str) -> list[Entry]:
    raw = path.read_text(encoding='utf-8')
    lines = raw.split('\n')
    offsets = []
    pos = 0
    for line in lines:
        offsets.append(pos)
        pos += len(line) + 1
    out: list[Entry] = []
    i = 0
    while i < len(lines):
        m = _STRING_LINE.match(lines[i])
        if not m:
            i += 1
            continue
        j = i
        text = ''
        while j < len(lines):
            m = _STRING_LINE.match(lines[j])
            if not m:
                break
            text += m.group(1)
            j += 1
        label = None
        k = i - 1
        if k >= 0:
            lm = _LABEL.match(lines[k].strip())
            if lm:
                label = lm.group(1)
        eos = text.endswith('$')
        if eos:
            text = text[:-1]
        if label is None:
            label = f'{rel}:{i + 1}'   # unlabeled continuation; not seen in pret
        out.append(Entry(label, 'inc', rel, offsets[i], offsets[j - 1] + len(lines[j - 1]),
                         text, eos, i + 1))
        i = j
    return out


_ESC_SPLIT = re.compile(r'((?:\\[nlp])|(?:\{[^}]*\}))')


def inc_lines(text: str, eos: bool) -> str:
    """Re-emits text as `.string` lines, one after every \\n \\l \\p."""
    parts: list[str] = []
    cur = ''
    for piece in _ESC_SPLIT.split(text):
        cur += piece
        if piece in ('\\n', '\\l', '\\p'):
            parts.append(cur)
            cur = ''
    if cur or not parts:
        parts.append(cur)
    if eos:
        parts[-1] += '$'
    return '\n'.join(f'\t.string "{p}"' for p in parts)


# ---------------------------------------------------------------------------
# C: _("...")
# ---------------------------------------------------------------------------

_C_TOKEN = re.compile(
    r'''(?P<ws>\s+)
      | (?P<lc>//[^\n]*)
      | (?P<bc>/\*.*?\*/)
      | (?P<pp>(?<![^\n])[ \t]*\#(?:[^\n\\]|\\\n|\\.)*)
      | (?P<str>"(?:[^"\\\n]|\\.)*")
      | (?P<chr>'(?:[^'\\\n]|\\.)*')
      | (?P<id>[A-Za-z_]\w*)
      | (?P<num>\d[\w.]*)
      | (?P<p>.)''', re.X | re.S)


@dataclass
class _Frame:
    kind: str                       # init | body
    idx: int = 0
    desig: str | None = None
    elem: list[str] = field(default_factory=list)
    nest: int = 0                   # ( and [ depth inside the element


_ATTRS = {'ALIGNED', '__attribute__', 'UNUSED', 'NOINLINE', 'NAKED'}


def _decl_name(tokens: list[str]) -> str:
    """The declarator of a top-level declaration: the last identifier at
    parenthesis depth 0 before its first `[`, `=` or function `(`."""
    last = '?'
    depth = 0
    i = 0
    while i < len(tokens):
        t = tokens[i]
        if depth == 0 and re.fullmatch(r'[A-Za-z_]\w*', t):
            last = t
        elif t == '(':
            if depth == 0 and last not in _ATTRS and last != '?':
                return last
            depth += 1
        elif t == ')':
            depth -= 1
        elif depth == 0 and t in ('[', '='):
            return last
        i += 1
    return last


def scan_c(path: Path, rel: str) -> list[Entry]:
    src = path.read_text(encoding='utf-8')
    toks: list[tuple[str, str, int, int]] = []   # (kind, text, start, end)
    for m in _C_TOKEN.finditer(src):
        k = m.lastgroup
        if k in ('ws', 'lc', 'bc', 'pp'):
            continue
        toks.append((k, m.group(), m.start(), m.end()))

    out: list[Entry] = []
    decl: list[str] = []          # tokens of the current top-level declaration
    stack: list[_Frame] = []
    body_ordinal: dict[str, int] = {}
    cur_name, cur_static = '?', False  # the top-level declaration the stack is inside; set where its first `{` opens
    i = 0
    n = len(toks)
    while i < n:
        k, t, s, e = toks[i]
        # _("...") [ "..." ]
        if k == 'id' and t == '_' and i + 1 < n and toks[i + 1][1] == '(':
            j = i + 2
            parts = []
            while j < n and toks[j][0] == 'str':
                parts.append(toks[j][1][1:-1])
                j += 1
            if parts and j < n and toks[j][1] == ')':
                text = ''.join(parts)
                if stack:
                    key = _make_key(rel, cur_name, cur_static, stack, body_ordinal)
                else:
                    key = _make_key(rel, _decl_name(decl), 'static' in decl, stack, body_ordinal)
                out.append(Entry(key, 'c', rel, s, toks[j][3], text, False,
                                 src.count('\n', 0, s) + 1))
                (stack[-1].elem if stack else decl).append('STR')
                i = j + 1
                continue
        if not stack:
            if t == '{':
                cur_name, cur_static = _decl_name(decl), 'static' in decl
                stack.append(_Frame('init' if decl and decl[-1] == '=' else 'body'))
                decl = []
            elif t == ';':
                decl = []
            else:
                decl.append(t)
            i += 1
            continue

        fr = stack[-1]
        if t == '{':
            nested_init = fr.kind == 'init' or (fr.elem and fr.elem[-1] == '=')
            stack.append(_Frame('init' if nested_init else 'body'))
        elif t == '}':
            stack.pop()
            if stack:
                stack[-1].elem.append('NEST')
        elif t in ('(', '['):
            fr.nest += 1
            fr.elem.append(t)
        elif t in (')', ']'):
            fr.nest -= 1
            fr.elem.append(t)
        elif t == ',' and fr.nest == 0 and fr.kind == 'init':
            fr.idx += 1
            fr.desig = None
            fr.elem = []
        elif t == ';' and fr.kind == 'body':
            fr.elem = []
        elif (t == '=' and fr.nest == 0 and fr.kind == 'init' and fr.desig is None
              and fr.elem and fr.elem[0] in ('[', '.')):
            fr.desig = ''.join(fr.elem)
            fr.elem = ['=']
        else:
            fr.elem.append(t)
        i += 1
    _uniquify(out)
    return out


def _make_key(rel: str, name: str, static: bool, stack: list[_Frame], body_ordinal: dict) -> str:
    if not stack:
        path = name
    elif stack[0].kind == 'body':
        n = body_ordinal.get(name, 0) + 1
        body_ordinal[name] = n
        path = f'{name}#{n}'
    else:
        path = name
        for fr in stack:
            if fr.kind != 'init':
                break
            path += fr.desig if fr.desig is not None else f'#{fr.idx}'
    return f'{rel}:{path}' if static else path


def _uniquify(entries: list[Entry]) -> None:
    seen: dict[str, int] = {}
    for e in entries:
        n = seen.get(e.key, 0) + 1
        seen[e.key] = n
        if n > 1:
            e.key = f'{e.key}~{n}'


# ---------------------------------------------------------------------------
# JSON map names
# ---------------------------------------------------------------------------

_JSON_NAME = re.compile(r'("id":\s*"(MAPSEC_\w+)",\s*"name":\s*")((?:[^"\\]|\\.)*)(")')


def scan_region_map(path: Path, rel: str) -> list[Entry]:
    src = path.read_text(encoding='utf-8')
    out = []
    for m in _JSON_NAME.finditer(src):
        out.append(Entry(f'{m.group(2)}.name', 'json', rel, m.start(3), m.end(3), m.group(3),
                         False, src.count('\n', 0, m.start()) + 1))
    return out


# ---------------------------------------------------------------------------
# Whole tree
# ---------------------------------------------------------------------------

C_ROOTS = ('src', 'include')
REGION_MAP_JSON = 'src/data/region_map/region_map_sections.json'
# Not game text: the extractor leaves them out.
IGNORED = (
    'data/text/braille.inc',    # braille glyphs, not letters
)


def scan(root: str | Path) -> list[Entry]:
    root = Path(root)
    out: list[Entry] = []
    for p in sorted((root / 'data').rglob('*')):
        if p.suffix in ('.inc', '.s') and p.is_file():
            rel = p.relative_to(root).as_posix()
            if rel in IGNORED:
                continue
            out += scan_inc(p, rel)
    for sub in C_ROOTS:
        for p in sorted((root / sub).rglob('*')):
            if p.suffix in ('.c', '.h') and p.is_file():
                rel = p.relative_to(root).as_posix()
                src = p.read_text(encoding='utf-8', errors='replace')
                if '_(' in src:
                    out += scan_c(p, rel)
    rm = root / REGION_MAP_JSON
    if rm.exists():
        out += scan_region_map(rm, REGION_MAP_JSON)
    return out


def check_unique(entries: list[Entry]) -> None:
    seen: dict[str, Entry] = {}
    for e in entries:
        if e.key in seen:
            o = seen[e.key]
            raise SystemExit(f'duplicate key {e.key!r}: {o.file}:{o.line} and {e.file}:{e.line}')
        seen[e.key] = e


def apply_text(root: Path, replacements: dict[str, str]) -> int:
    """Rewrites the sources in `root`: key -> new text. Returns the number of
    entries replaced. A key that is not in the tree is an error."""
    entries = scan(root)
    check_unique(entries)
    by_key = {e.key: e for e in entries}
    missing = sorted(set(replacements) - set(by_key))
    if missing:
        raise SystemExit(f'{len(missing)} key(s) not in the tree, first: {missing[0]}')
    by_file: dict[str, list[Entry]] = {}
    for key in replacements:
        e = by_key[key]
        by_file.setdefault(e.file, []).append(e)
    for rel, es in by_file.items():
        path = root / rel
        src = path.read_text(encoding='utf-8')
        for e in sorted(es, key=lambda x: x.start, reverse=True):
            new = replacements[e.key]
            if e.kind == 'inc':
                rep = inc_lines(new, e.eos)
            elif e.kind == 'c':
                rep = f'_("{new}")'
            else:
                rep = new
            src = src[:e.start] + rep + src[e.end:]
        path.write_text(src, encoding='utf-8')
    return len(replacements)


def dump_json(entries: list[Entry]) -> str:
    return json.dumps([{'key': e.key, 'kind': e.kind, 'file': e.file, 'line': e.line,
                        'text': e.text, 'words': e.words} for e in entries],
                      ensure_ascii=False, indent=1)
