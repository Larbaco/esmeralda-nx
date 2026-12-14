#!/usr/bin/env python3
"""Where pret's build pulls binary files in: INCBIN, INCGFX and .incbin.

    incbin.py PRET      list each site's file in the build copy PRET: "c|asm<TAB>path"

pret's C names a file with INCBIN_U8/16/32("path", ...) (tools/preproc
expands it into an initializer list) or INCGFX_U8/16/32("source",
".ext"[, "args"]), which names build/assets/<source><args><ext>, the file
pret's graphics rules convert. Its data assembly names one with
`.incbin "path"`. Paths are relative to the pret build copy.

Shared by tools/dist/leak-check.py (what counts as INCBIN content),
tools/dist/gen-rom-table.py (what the table must cover) and
tools/dist/romassets.py (the from-ROM build), with the C tokenizer the last
one rewrites declarations with, and the asset table's reader.
"""

import os
import re
import sys

INC_UNITS = {"INCBIN_U8": 1, "INCBIN_U16": 2, "INCBIN_U32": 4,
             "INCGFX_U8": 1, "INCGFX_U16": 2, "INCGFX_U32": 4}
GRAPHICS_ROOT = "build/assets/"  # tools/pretcc runs preproc with -g build/assets
INCBIN_RE = re.compile(r'^(\s*)\.incbin\s+"([^"]+)"\s*(.*)$')


class IncbinError(Exception):
    pass


def load_table(path):
    """platform/dist/rom_assets.tsv (tools/dist/gen-rom-table.py):
    {asset path: (rom offset, size, sha1)}"""
    table = {}
    with open(path, encoding="utf-8") as f:
        for number, line in enumerate(f, 1):
            line = line.rstrip("\n")
            if not line or line.startswith("#"):
                continue
            fields = line.split("\t")
            if len(fields) != 4:
                raise IncbinError("%s:%d: expected path, offset, size, sha1" % (path, number))
            table[fields[0]] = (int(fields[1], 0), int(fields[2]), fields[3])
    return table


def load_own_assets(path):
    """platform/dist/own_assets.txt: the INCBIN'd files that are the port's
    own (a patch changed or added them), so not in the ROM: one path per
    line, '#' comments. A missing file is an empty list."""
    if not os.path.exists(path):
        return set()
    with open(path, encoding="utf-8") as f:
        return {line.split("#", 1)[0].strip() for line in f} - {""}


# ---------------------------------------------------------------------------
# C tokens and the INC macros
# ---------------------------------------------------------------------------

TOKEN_RE = re.compile(r"""
   (?P<pp>^[ \t]*\#[^\n]*)
  |(?P<ws>[ \t\r\f\v]+|\n|//[^\n]*|/\*.*?\*/)
  |(?P<str>(?:L|u8|u|U)?"(?:\\.|[^"\\\n])*")
  |(?P<chr>(?:L|u|U)?'(?:\\.|[^'\\\n])*')
  |(?P<id>[A-Za-z_]\w*)
  |(?P<num>\.?[0-9](?:[eEpP][+-]|[0-9A-Za-z_.])*)
  |(?P<op>\.\.\.|<<=|>>=|->|\+\+|--|<<|>>|<=|>=|==|!=|&&|\|\||[-+*/%&|^]=|\S)
""", re.X | re.M | re.S)

OPENERS = {"(": ")", "[": "]", "{": "}"}


class Token:
    __slots__ = ("kind", "text", "start", "end")

    def __init__(self, kind, text, start, end):
        self.kind, self.text, self.start, self.end = kind, text, start, end

    def __repr__(self):
        return "Token(%r)" % self.text


def tokens(text):
    """The significant tokens: no whitespace, comments or # lines."""
    out = []
    pos = 0
    for match in TOKEN_RE.finditer(text):
        if match.start() != pos:
            raise IncbinError("cannot tokenize at offset %d" % pos)
        pos = match.end()
        kind = match.lastgroup
        if kind not in ("ws", "pp"):
            out.append(Token(kind, match.group(), match.start(), match.end()))
    if pos != len(text):
        raise IncbinError("cannot tokenize at offset %d" % pos)
    return out


def matching(toks, i):
    """Index of the bracket that closes toks[i]."""
    stack = []
    for j in range(i, len(toks)):
        t = toks[j].text
        if t in OPENERS:
            stack.append(OPENERS[t])
        elif t in (")", "]", "}"):
            if not stack or stack.pop() != t:
                raise IncbinError("unbalanced %r" % t)
            if not stack:
                return j
    raise IncbinError("unclosed %r" % toks[i].text)


def is_inc(toks, i):
    return toks[i].kind == "id" and toks[i].text in INC_UNITS and i + 1 < len(toks) and toks[i + 1].text == "("


def string_value(tok):
    if tok.kind != "str" or not tok.text.startswith('"'):
        raise IncbinError("expected a plain string literal, got %s" % tok.text)
    return tok.text[1:-1].encode().decode("unicode_escape")


def inc_call(toks, i):
    """(unit, [files], index after the call) for the INC macro at toks[i]."""
    macro = toks[i].text
    close = matching(toks, i + 1)
    args, j = [], i + 2
    while j < close:
        args.append(string_value(toks[j]))
        j += 1
        if j < close:
            if toks[j].text != ",":
                raise IncbinError("%s: expected ',' between arguments" % macro)
            j += 1
    if macro.startswith("INCBIN"):
        files = args
    else:
        # tools/preproc c_file.cpp TryConvertIncgfx: root + source + arguments
        # with each non-alphanumeric character as '_' + extensions.
        if len(args) not in (2, 3):
            raise IncbinError("%s takes 2 or 3 arguments" % macro)
        extra = "".join(c if c.isalnum() else "_" for c in (args[2] if len(args) == 3 else ""))
        files = [GRAPHICS_ROOT + args[0] + extra + args[1]]
    if not files:
        raise IncbinError("%s with no file" % macro)
    return INC_UNITS[macro], files, close + 1


# ---------------------------------------------------------------------------
# Sites
# ---------------------------------------------------------------------------

def c_sources(pret):
    for root in ("src", "include"):
        for directory, _, names in os.walk(os.path.join(pret, root)):
            for n in sorted(names):
                if n.endswith((".c", ".h")):
                    yield os.path.join(directory, n)


def asm_sources(pret):
    for root in ("data", "sound", "asm"):
        for directory, _, names in os.walk(os.path.join(pret, root)):
            for n in sorted(names):
                if n.endswith((".s", ".inc")):
                    yield os.path.join(directory, n)


def site_files(pret):
    """Sorted {(kind, path)} of every INC and .incbin in pret's sources."""
    found = set()
    for source in c_sources(pret):
        with open(source, encoding="utf-8", errors="replace") as f:
            text = f.read()
        if "INCBIN_U" not in text and "INCGFX_U" not in text:
            continue
        toks = tokens(text)
        for i in range(len(toks)):
            if is_inc(toks, i):
                for file in inc_call(toks, i)[1]:
                    found.add(("c", file))
    for source in asm_sources(pret):
        with open(source, encoding="utf-8", errors="replace") as f:
            for line in f:
                match = INCBIN_RE.match(line)
                if match:
                    found.add(("asm", match.group(2)))
    return sorted(found)


def main(argv):
    if len(argv) != 2:
        sys.stderr.write(__doc__)
        return 2
    try:
        for kind, path in site_files(argv[1]):
            print("%s\t%s" % (kind, path))
    except (IncbinError, OSError) as error:
        sys.stderr.write("incbin: %s\n" % error)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
