"""pret's text model: the charmap, the glyph widths and the layout of a string.

Reads a pret tree (the pinned submodule or a patched build copy):
  charmap.txt     which characters the game can print, and their codes
  src/fonts.c     the width of every glyph in each Latin font
A string is measured the way the text printer places it: one run of glyphs per
line, a line ending at \\n, \\l or \\p; {CODES} that print nothing take no room.
"""
from __future__ import annotations

import re
from dataclasses import dataclass, field
from pathlib import Path

FONT_ARRAYS = {
    'small': 'gFontSmallLatinGlyphWidths',
    'normal': 'gFontNormalLatinGlyphWidths',
    'short': 'gFontShortLatinGlyphWidths',
    'narrow': 'gFontNarrowLatinGlyphWidths',
    'small_narrow': 'gFontSmallNarrowLatinGlyphWidths',
}

# How wide a placeholder is when its value is not known: the widest value the
# game puts there in the slice, in dots of the normal font. A fit profile or a
# catalog record overrides them (`% var STR_VAR_1=70`).
DEFAULT_VAR_WIDTHS = {
    'PLAYER': 48, 'RIVAL': 48, 'STR_VAR_1': 60, 'STR_VAR_2': 60, 'STR_VAR_3': 60,
    'KUN': 0, 'VERSION': 42, 'AQUA': 48, 'MAGMA': 48, 'ARCHIE': 48, 'MAXIE': 48,
    'KYOGRE': 48, 'GROUDON': 48,
}
# {B_...} placeholders of the battle strings: a move or an item, a mon with
# "Wild " or "Foe " in front, a trainer.
BATTLE_VAR_WIDTH = {
    'NAME_WITH_PREFIX': 90, 'MON': 66, 'BUFF': 78, 'MOVE': 78, 'ITEM': 72, 'ABILITY': 78,
    'TRAINER': 66, 'CLASS': 90, 'LINK': 48,
}

# Codes that print nothing (and take no horizontal room).
_SILENT = {
    'COLOR', 'HIGHLIGHT', 'SHADOW', 'COLOR_HIGHLIGHT_SHADOW', 'PALETTE', 'FONT', 'RESET_FONT',
    'PAUSE', 'PAUSE_UNTIL_PRESS', 'WAIT_SE', 'PLAY_BGM', 'ESCAPE', 'FILL_WINDOW', 'PLAY_SE',
    'MIN_LETTER_SPACING', 'JPN', 'ENG', 'PAUSE_MUSIC', 'RESUME_MUSIC', 'NAME_END', 'DYNAMIC',
    'FONT_SMALL', 'FONT_NORMAL', 'FONT_SHORT', 'FONT_NARROW', 'FONT_SMALL_NARROW',
}


class Charmap:
    def __init__(self, path: Path):
        self.chars: dict[str, list[int]] = {}
        self.consts: dict[str, list[int]] = {}
        section_latin = True
        for raw in path.read_text(encoding='utf-8').split('\n'):
            if raw.startswith('@ Hiragana'):
                section_latin = False
            line = raw.split('@', 1)[0].strip() if not raw.startswith("'@'") else raw.strip()
            m = re.fullmatch(r"'(\\?.)'\s*=\s*((?:[0-9A-F]{2}\s*)+)", line)
            if m and section_latin:
                ch = m.group(1)
                ch = ch[1:] if ch.startswith('\\') else ch
                self.chars[ch] = [int(x, 16) for x in m.group(2).split()]
                continue
            m = re.fullmatch(r"([A-Za-z_][A-Za-z_0-9]*)\s*=\s*((?:[0-9A-F]{2}\s*)+)", line)
            if m:
                self.consts[m.group(1)] = [int(x, 16) for x in m.group(2).split()]
        # ASCII letters are written in the charmap as 'A' = BB ...
        for c in ' ':
            self.chars.setdefault(c, [0])

    def code(self, ch: str) -> int | None:
        v = self.chars.get(ch)
        return v[0] if v else None


class Widths:
    def __init__(self, fonts_c: Path):
        src = fonts_c.read_text(encoding='utf-8')
        self.table: dict[str, list[int]] = {}
        for font, name in FONT_ARRAYS.items():
            m = re.search(re.escape(name) + r'\[\]\s*=\s*\{([^}]*)\}', src)
            if not m:
                raise SystemExit(f'{fonts_c}: no {name}')
            self.table[font] = [int(x) for x in re.findall(r'\d+', m.group(1))]

    def width(self, font: str, code: int) -> int:
        return self.table[font][code]


# ---------------------------------------------------------------------------
# Tokens of a string
# ---------------------------------------------------------------------------

_TOK = re.compile(r'\\(?P<esc>.)|\{(?P<code>[^}]*)\}|(?P<ch>.)', re.S)


def tokens(text: str):
    """Yields ('esc', c) | ('code', 'NAME args') | ('ch', c)."""
    for m in _TOK.finditer(text):
        if m.group('esc') is not None:
            yield ('esc', m.group('esc'))
        elif m.group('code') is not None:
            yield ('code', m.group('code').strip())
        else:
            yield ('ch', m.group('ch'))


_LAYOUT_ARGS = {'CLEAR_TO', 'CLEAR', 'SKIP', 'SHIFT_RIGHT', 'SHIFT_DOWN', 'PAUSE', 'MIN_LETTER_SPACING'}


def placeholders(text: str) -> list[str]:
    """The {CODES} of a string, sorted. Codes whose argument is a position or a
    time (CLEAR_TO 56, PAUSE 32) count by name: a translation may move them."""
    out = []
    for k, c in tokens(text):
        if k == 'code':
            name = c.split()[0] if c else c
            out.append(name if name in _LAYOUT_ARGS else c)
    return sorted(out)


@dataclass
class Line:
    width: int
    end: str = ''           # '' | n | l | p  (what ended it)
    text: str = ''


@dataclass
class Layout:
    lines: list[Line] = field(default_factory=list)
    bad_chars: list[str] = field(default_factory=list)


def layout(text: str, font: str, cm: Charmap, widths: Widths,
           var_widths: dict[str, int] | None = None) -> Layout:
    """Places `text` the way the printer does and returns each line's width."""
    out = Layout()
    vw = dict(DEFAULT_VAR_WIDTHS)
    vw.update(var_widths or {})
    cur_font = font
    x = 0
    buf = ''
    for kind, val in tokens(text):
        if kind == 'esc':
            if val in 'nlp':
                out.lines.append(Line(x, val, buf))
                x, buf = 0, ''
                continue
            ch = val   # \" and \\ print the character
            code = cm.code(ch)
            if code is None:
                out.bad_chars.append(ch)
                continue
            x += widths.width(cur_font, code)
            buf += ch
        elif kind == 'ch':
            code = cm.code(val)
            if code is None:
                out.bad_chars.append(val)
                continue
            x += widths.width(cur_font, code)
            buf += val
        else:
            name = val.split()[0] if val else ''
            args = val.split()[1:]
            if name in ('FONT_SMALL', 'FONT_NORMAL', 'FONT_SHORT', 'FONT_NARROW', 'FONT_SMALL_NARROW'):
                cur_font = name[5:].lower()
            elif name == 'RESET_FONT':
                cur_font = font
            elif name == 'FONT' and args:
                pass
            elif name in ('SHIFT_RIGHT', 'SKIP'):
                x = int(args[0])            # absolute from the left of the line
            elif name == 'CLEAR_TO':
                x = max(x, int(args[0]))
            elif name == 'CLEAR':
                x += int(args[0])
            elif name in _SILENT:
                pass
            elif name in vw:
                x += vw[name]
            elif name in cm.consts and name.endswith('_BUTTON'):
                # the buttons' icons are glyphs ({B_BUTTON} is not a battle variable)
                for b in cm.consts[name]:
                    x += widths.width(cur_font, b)
            elif name.startswith('B_'):
                x += _battle_var_width(name, vw)
            elif name in cm.consts:
                for b in cm.consts[name]:
                    if b < 0xF7 and name not in ('NAME_END',):
                        x += widths.width(cur_font, b)
            else:
                x += 0
    if buf or not out.lines or x:
        out.lines.append(Line(x, '', buf))
    return out


def _battle_var_width(name: str, vw: dict[str, int]) -> int:
    if name in vw:
        return vw[name]
    if 'NAME_WITH_PREFIX' in name:
        return vw.get('__PREFIXED__', BATTLE_VAR_WIDTH['NAME_WITH_PREFIX'])
    if 'MON' in name and 'NAME' in name:
        return BATTLE_VAR_WIDTH['MON']
    if 'BUFF' in name or 'COPY_VAR' in name:
        return BATTLE_VAR_WIDTH['BUFF']
    if 'MOVE' in name:
        return BATTLE_VAR_WIDTH['MOVE']
    if 'ITEM' in name:
        return BATTLE_VAR_WIDTH['ITEM']
    if 'ABILITY' in name:
        return BATTLE_VAR_WIDTH['ABILITY']
    if 'CLASS' in name:
        return BATTLE_VAR_WIDTH['CLASS']
    if 'TRAINER' in name or 'PLAYER' in name or 'PARTNER' in name or 'LINK' in name:
        return BATTLE_VAR_WIDTH['TRAINER']
    return 66
