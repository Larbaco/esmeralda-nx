#!/usr/bin/env python3
"""Binary assets from the player's ROM (docs/DISTRIBUTION.md, D1 and D3).

pret's C pulls binary files into arrays with INCBIN_U8/16/32 and
INCGFX_U8/16/32, which tools/preproc expands into initializer lists, and its
data assembly pulls them in with `.incbin`. With ESMERALDA_ASSETS_FROM_ROM
the build keeps every such object, with its name, type and size, but not its
bytes: the bytes are copied from the verified ROM at boot (platform/
rom_assets.c), using a site registry that this tool emits beside each object.

    romassets.py c   TABLE PRET FILE    rewrite a cpp output in place (tools/pretcc)
    romassets.py asm TABLE PRET         filter data assembly, stdin to stdout (tools/asm/pretas)
    romassets.py --self-test            compile and run declarations of each shape ($CC, default cc)

TABLE is platform/dist/rom_assets.tsv (tools/dist/gen-rom-table.py): for each
asset file, its ROM offset, size and SHA-1, never its bytes. PRET is the pret
build copy, where the files are; each one's size and SHA-1 must equal the
table's, so a table that does not describe this build fails the build.

C: a definition whose initializer holds INC macros,

    static const u16 sFoo[] = INCBIN_U16("a.gbapal");

becomes writable zeroed storage, the original name as an asm alias of it,
and one registry entry per file:

    static u16 sFoo__rom[] __attribute__((section(".bss.romasset"), used, aligned(16))) = {[15] = 0};
    extern const u16 sFoo[sizeof(sFoo__rom) / sizeof(sFoo__rom[0])];
    __asm__(".type sFoo, %object\\n.set sFoo, sFoo__rom");
    static const struct romasset_site__ sFoo__romsites[] ... = {{ (const char *)&sFoo__rom + 0, OFF, 32 }};

The compiler sees `sFoo` only as an extern without an initializer, so it
cannot fold a read of it to the zeros (it would, through an alias attribute
or a const definition); the storage is not const, so the boot copy may write
it. An INC inside a larger initializer (a row of a palette table, a struct
member) is located by its designator path; a positional INC is allowed only
where every element of its brace level is one, so the path is an index.

D3 feeds the same filters with encoded strings as virtual files. Their
content hashes resolve to ROM offsets in rom_text.tsv (romtext.py).

Assembly: `.incbin "path"` becomes `.space SIZE` under a local label, plus a
registry entry in the same section, and the file's read-only sections become
.data so the boot copy may write them.

The registry entry is {const void *dst; u32 rom_offset; u32 size;}, 16 bytes,
in section romasset_sites; each contribution is 16-aligned, and the zero
padding the linker may put between them reads as an entry of size 0.
"""

import hashlib
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # python3 -I leaves it off
import romtext  # noqa: E402
import romfonts  # noqa: E402
from incbin import (INCBIN_RE, OPENERS, IncbinError, inc_call, is_inc, load_own_assets, load_table,  # noqa: E402
                    matching, tokens)

SITE_SECTION = "romasset_sites"
BSS_SECTION = ".bss.romasset"
DATA_SECTION = ".data.romasset"


# ---------------------------------------------------------------------------
# The table
# ---------------------------------------------------------------------------

class Assets:
    """The table, checked against the build copy's files as they are used."""

    def __init__(self, table_path, pret):
        self.table = load_table(table_path)
        self.own = load_own_assets(os.path.join(os.path.dirname(table_path), "own_assets.txt"))
        self.table_path = table_path
        self.pret = pret
        self.checked = {}
        self.widths = {}
        self.index = romtext.TextIndex()

    def text_asset(self, data):
        path = "text/" + romtext.digest(data)
        self.checked[path] = self.index.entry(data)
        return path

    def kept(self, files):
        """True if an INC's files are all our own (compiled in as before)."""
        own = [f in self.own for f in files]
        if any(own) and not all(own):
            raise IncbinError("one INC names both own and ROM files: %s" % files)
        return all(own)

    def entry(self, path):
        """(rom offset, size) of a file the build uses."""
        if path in self.checked:
            return self.checked[path]
        if path not in self.table:
            raise IncbinError("%s is not in %s (rerun tools/dist/gen-rom-table.py)" % (path, self.table_path))
        offset, size, sha1 = self.table[path]
        if path in self.widths:
            data = self.widths[path]
        else:
            with open(os.path.join(self.pret, path), "rb") as f:
                data = romfonts.original_asset(path, f.read())
        if len(data) != size or hashlib.sha1(data).hexdigest() != sha1:
            raise IncbinError("%s differs from %s's entry (rerun tools/dist/gen-rom-table.py)"
                              % (path, self.table_path))
        self.checked[path] = (offset, size)
        return offset, size


# ---------------------------------------------------------------------------
# C: top-level items and their initializers
# ---------------------------------------------------------------------------

def top_level_items(toks):
    """(first, last) token index of each top-level declaration or function."""
    items, first, stack, has_eq = [], 0, [], False
    for k, tok in enumerate(toks):
        t = tok.text
        if t in OPENERS:
            stack.append((OPENERS[t], k))
        elif t in (")", "]", "}"):
            want, opened = stack.pop()
            if want != t:
                raise IncbinError("unbalanced %r" % t)
            # A function body ends its item; a struct body or an initializer does not.
            if t == "}" and not stack and not has_eq and opened > 0 and toks[opened - 1].text == ")":
                items.append((first, k))
                first, has_eq = k + 1, False
        elif not stack and t == "=":
            has_eq = True
        elif not stack and t == ";":
            items.append((first, k))
            first, has_eq = k + 1, False
    return items


def strip_attributes(toks):
    """(tokens without __attribute__((...)) groups, the groups' text)."""
    kept, attrs, i = [], [], 0
    while i < len(toks):
        if toks[i].text in ("__attribute__", "__attribute") and i + 1 < len(toks) and toks[i + 1].text == "(":
            close = matching(toks, i + 1)
            attrs.append(" ".join(t.text for t in toks[i:close + 1]))
            i = close + 1
        else:
            kept.append(toks[i])
            i += 1
    return kept, attrs


def walk_initializer(toks, i, end, path, out):
    """Parse one initializer at toks[i:end]; add an (INC span, path) to out for
    each INC. Returns the index after it."""
    if is_inc(toks, i):
        _, _, after = inc_call(toks, i)
        out.append(((i, after), path))
        return after
    if toks[i].text == "{":
        close = matching(toks, i)
        walk_list(toks, i + 1, close, path, out)
        return close + 1
    # A scalar expression: up to the ',' or the end at this level.
    j = i
    while j < end and toks[j].text != ",":
        if toks[j].text in OPENERS:
            j = matching(toks, j)
        j += 1
    if any(is_inc(toks, k) for k in range(i, j)):
        raise IncbinError("an INC inside an expression")
    return j


def walk_list(toks, i, end, path, out):
    """The elements of a brace list toks[i:end]."""
    elements = []  # (designator text or None, start, after)
    while i < end:
        designator = []
        while toks[i].text in ("[", "."):
            if toks[i].text == "[":
                close = matching(toks, i)
                designator.append(" ".join(t.text for t in toks[i:close + 1]))
                i = close + 1
            else:
                designator.append("." + toks[i + 1].text)
                i += 2
        if designator:
            if toks[i].text != "=":
                raise IncbinError("expected '=' after a designator")
            i += 1
        start = i
        found = []
        i = walk_initializer(toks, i, end, "", found)
        elements.append((designator, start, found))
        if i < end:
            if toks[i].text != ",":
                raise IncbinError("expected ',' in an initializer list, got %r" % toks[i].text)
            i += 1
    positional_inc = any(not e[0] and is_inc(toks, e[1]) for e in elements)
    if positional_inc and any(e[0] or not (is_inc(toks, e[1]) or toks[e[1]].text == "{") for e in elements):
        # A positional INC beside a scalar or a designator could be a struct
        # member reached by brace elision; its address would not be an index.
        raise IncbinError("a positional INC beside a scalar or designated initializer")
    index = 0
    for designator, start, found in elements:
        if designator:
            here = path + "".join(designator)
            first = designator[0]
            index = ("(%s) + 1" % first[1:-1].strip()) if first.startswith("[") else None
        else:
            if index is None and found:
                raise IncbinError("an INC after a member designator, at a member it does not name")
            here = "%s[%s]" % (path, index)
            if index is not None:
                index = index + 1 if isinstance(index, int) else "(%s) + 1" % index
        for span, sub in found:
            out.append((span, here + sub))


def transform_item(toks, first, last, assets, text, state):
    """The replacement text for the declaration toks[first..last] (its ';')."""
    item = toks[first:last + 1]
    if item[-1].text != ";":
        raise IncbinError("an INC outside a declaration's initializer")
    eq = None
    depth = 0
    for k, tok in enumerate(item):
        if tok.text in OPENERS:
            depth += 1
        elif tok.text in (")", "]", "}"):
            depth -= 1
        elif depth == 0 and tok.text == "=":
            eq = k
            break
    if eq is None:
        raise IncbinError("an INC outside a declaration's initializer")
    if any(is_inc(item, k) for k in range(eq)):
        raise IncbinError("an INC before a declaration's '='")
    decl, attrs = strip_attributes(item[:eq])
    # The declarator: NAME followed by its array dimensions.
    depth, name_at = 0, None
    for k, tok in enumerate(decl):
        if tok.text == "[" and depth == 0:
            name_at = k - 1
            break
        if tok.text in OPENERS:
            depth += 1
        elif tok.text in (")", "]", "}"):
            depth -= 1
        elif tok.text == "," and depth == 0:
            raise IncbinError("several declarators in one INC declaration")
        elif tok.text == "(":
            raise IncbinError("a parenthesized declarator")
    if name_at is None:
        name_at = len(decl) - 1
    if name_at < 0 or decl[name_at].kind != "id":
        raise IncbinError("cannot find the declared name")
    name = decl[name_at].text
    prefix = [t.text for t in decl[:name_at]]
    dims = decl[name_at + 1:]
    if "extern" in prefix or "typedef" in prefix:
        raise IncbinError("%s: an INC in an extern or typedef" % name)
    is_static = "static" in prefix
    base = [t for t in prefix if t != "static"]

    # The initializer, its INC spans and their designator paths.
    init_start, init_end = first + eq + 1, last
    found = []
    after = walk_initializer(toks, init_start, init_end, "", found)
    if after != init_end:
        raise IncbinError("%s: unexpected text after the initializer" % name)
    # An INC of our own files stays as it is, for preproc to expand.
    found = [(span, path) for span, path in found if not assets.kept(inc_call(toks, span[0])[1])]
    if not found:
        return None
    whole = len(found) == 1 and found[0][0] == (init_start, init_end)
    one_dim = bool(dims) and dims[0].text == "[" and matching(dims, 0) == len(dims) - 1
    in_inc = set(k for (i, j), _ in found for k in range(i, j))
    only_incs = all(toks[k].text in ("{", "}", ",") for k in range(init_start, init_end) if k not in in_inc)

    sites, checks = [], []
    pieces, cursor = [], toks[init_start].start
    for (i, j), path in found:
        unit, files, _ = inc_call(toks, i)
        total, offset = 0, 0
        for file in files:
            rom_offset, size = assets.entry(file)
            if size:
                # High bit of the offset requests patch 0110 after the copy.
                if file in assets.widths or romfonts.LATIN.fullmatch(file):
                    rom_offset |= 1 << 31
                sites.append(("(const char *)&%s__rom%s + %d" % (name, path, offset), rom_offset, size))
            offset += size
            total += size
        if total % unit:
            raise IncbinError("%s: %s is not a whole number of %d-byte units" % (name, files, unit))
        count = total // unit
        if count == 0:
            raise IncbinError("%s: an empty INC" % name)
        if files[0].startswith("text/"):
            checks.append(f'_Static_assert(sizeof({name}__rom{path}) >= {count}, "text exceeds {name}");')
        zeros = "{[%d] = 0}" % (count - 1) if whole and one_dim else "{" + ",".join(["0"] * count) + "}"
        pieces.append(text[cursor:toks[i].start])
        pieces.append(zeros)
        cursor = toks[j - 1].end
    pieces.append(text[cursor:toks[init_end].start])
    initializer = "".join(pieces)

    section = BSS_SECTION if only_incs else DATA_SECTION
    storage_attrs = " ".join(attrs + ['__attribute__((section("%s"), used, aligned(16)))' % section])
    # _Alignof(name) in pret's copy macros reads the declared alignment.
    extern_attrs = "".join(" " + a for a in attrs if re.search(r"\baligned\b", a))
    if is_static:
        # The alias is a local symbol. Without "hidden", -fPIC code reaches an
        # extern through the GOT, and the assembler turns a GOT reloc against
        # a local symbol into one against its section plus an addend, which
        # AArch64 ld resolves to the section's start: every static would read
        # the first object of .bss.romasset. Hidden, it is PC-relative.
        extern_attrs += ' __attribute__((visibility("hidden")))'

    dims_text = " ".join(t.text for t in dims)
    if dims:
        close = matching(dims, 0)
        first_dim = " ".join(t.text for t in dims[1:close])
        count = first_dim if first_dim else "sizeof(%s__rom) / sizeof(%s__rom[0])" % (name, name)
        extern_dims = "[%s] %s" % (count, " ".join(t.text for t in dims[close + 1:]))
    else:
        extern_dims = ""
    storage_type = " ".join(t for t in base if t != "const")
    out = []
    if not state.get("struct"):
        out.append("struct romasset_site__ { const void *dst; unsigned int rom_offset, size; };")
        state["struct"] = True
    out.append("static %s %s__rom%s %s = %s;" % (storage_type, name, dims_text, storage_attrs, initializer))
    out.extend(checks)
    out.append("extern %s %s%s%s;" % (" ".join(base), name, extern_dims, extern_attrs))
    directives = ([".globl %s" % name] if not is_static else []) + [".type %s, %%object" % name,
                                                                     ".set %s, %s__rom" % (name, name)]
    out.append('__asm__("%s");' % "\\n".join(directives))
    if sites:
        entries = ", ".join("{ %s, %#x, %d }" % site for site in sites)
        out.append('static const struct romasset_site__ %s__romsites[] __attribute__((section("%s"), used, '
                   'aligned(16))) = { %s };' % (name, SITE_SECTION, entries))
    return " ".join(out)


def transform_c(text, assets):
    """The cpp output with every INC object made a ROM asset."""
    if "LatinGlyphWidths" in text:
        assets.widths = romfonts.width_assets(text)
        text = romfonts.WIDTHS.sub(lambda m: f'{m[1]}[] = INCBIN_U8("{m[1]}")', text)
    # Reuse the declaration and subobject handling below. A synthetic
    # path is resolved only in memory, before pret expands the other INCs.
    parts, cursor = [], 0
    for a, b, data in romtext.c_literals(text, assets.pret):
        if data:
            parts.extend((text[cursor:a], f'INCBIN_U8("{assets.text_asset(data)}")',
                          "\n" * text.count("\n", a, b)))
            cursor = b
    if parts:
        text = "".join(parts) + text[cursor:]
    toks = tokens(text)
    state = {}
    replacements = []
    for first, last in top_level_items(toks):
        if any(is_inc(toks, k) for k in range(first, last + 1)):
            try:
                new = transform_item(toks, first, last, assets, text, state)
            except IncbinError as error:
                line = text.count("\n", 0, toks[first].start) + 1
                raise IncbinError("line %d: %s" % (line, error))
            if new is None:
                continue
            start, end = toks[first].start, toks[last].end
            replacements.append((start, end, new + "\n" * text.count("\n", start, end)))
    out, cursor = [], 0
    for start, end, new in replacements:
        out.append(text[cursor:start])
        out.append(new)
        cursor = end
    out.append(text[cursor:])
    return "".join(out)


# ---------------------------------------------------------------------------
# Assembly
# ---------------------------------------------------------------------------

READ_ONLY_SECTION_RE = re.compile(r'^(\s*)\.section\s+\.(?:rodata|data\.rel\.ro)\b[^;\n]*$')
BARE_RODATA_RE = re.compile(r'^(\s*)\.rodata\s*$')


def transform_asm(lines, assets):
    lines = [f'.incbin "{assets.text_asset(line)}"\n' if isinstance(line, bytes) else line
             for line in romtext.asm_blocks(lines)]
    if not any(INCBIN_RE.match(line) for line in lines):
        return lines
    out, label = [], 0
    for line in lines:
        match = INCBIN_RE.match(line)
        if match:
            indent, path, rest = match.groups()
            if assets.kept([path]):
                out.append(line)
                continue
            if rest.strip() and not rest.strip().startswith(("@", "//")):
                raise IncbinError(".incbin with an offset or length: %s" % line.strip())
            rom_offset, size = assets.entry(path)
            out.append(".Lromasset_%d:\n" % label)
            out.append("%s.space %d\n" % (indent, size))
            out.append('\t.pushsection %s, "aw", @progbits\n\t.balign 16\n' % SITE_SECTION)
            out.append("\t.quad .Lromasset_%d\n\t.4byte %#x, %d\n\t.popsection\n" % (label, rom_offset, size))
            label += 1
            continue
        if ".incbin" in line.split("@")[0]:
            raise IncbinError("an .incbin this filter does not read: %s" % line.strip())
        if READ_ONLY_SECTION_RE.match(line) or BARE_RODATA_RE.match(line):
            line = re.sub(r"^(\s*).*$", r'\1.section .data, "aw", @progbits', line.rstrip("\n")) + "\n"
        out.append(line)
    return out


# ---------------------------------------------------------------------------
# Self-test: each shape of INC declaration, compiled, filled and read back
# ---------------------------------------------------------------------------

SELF_TEST_FILES = {"a.bin": bytes(range(0x41, 0x49)), "b.bin": bytes(range(0x61, 0x67)),
                   "build/assets/g.png_x_2.4bpp": bytes(range(0x81, 0x8d))}
SELF_TEST_C = r"""
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32;
extern const u16 gPal[];
const u16 gPal[] = INCBIN_U16("a.bin");
static const u32 __attribute__((aligned(4))) sGfx[] = INCGFX_U32("g.png", ".4bpp", "-x 2");
static const u16 sRows[][4] = { INCBIN_U16("a.bin"), {}, INCBIN_U16("b.bin") };
static const u8 sFlat[][4] = INCBIN_U8("a.bin", "b.bin");
struct S { int x; u16 pal[4]; };
static const struct S sStructs[] = { { .x = 7, .pal = INCBIN_U16("b.bin") }, [2] = { .pal = INCBIN_U16("a.bin"), .x = 9 } };
struct site { const void *dst; unsigned int rom_offset, size; };
extern const struct site __start_romasset_sites[], __stop_romasset_sites[];
extern void *memcpy(void *, const void *, unsigned long);
extern const unsigned char rom[];
int main(void)
{
    for (const struct site *s = __start_romasset_sites; s < __stop_romasset_sites; s++)
        if (s->size)
            memcpy((void *)s->dst, rom + s->rom_offset, s->size);
    return !(sizeof gPal == 8 && gPal[1] == 0x4443 && sizeof sGfx == 12 && sGfx[2] == 0x8c8b8a89
             && _Alignof(sGfx) >= 4 && sizeof sRows == 24 && sRows[0][3] == 0x4847 && sRows[1][0] == 0
             && sRows[2][2] == 0x6665 && sRows[2][3] == 0 && sizeof sFlat == 16 && sFlat[2][1] == 0x62
             && sFlat[3][1] == 0x66 && sFlat[3][2] == 0 && sizeof sStructs == 3 * sizeof(struct S)
             && sStructs[0].x == 7 && sStructs[0].pal[2] == 0x6665 && sStructs[1].x == 0
             && sStructs[2].x == 9 && sStructs[2].pal[3] == 0x4847);
}
"""


def self_test():
    import subprocess
    import tempfile
    with tempfile.TemporaryDirectory() as work:
        rom = bytearray(range(256))
        rows = []
        for k, (path, data) in enumerate(sorted(SELF_TEST_FILES.items())):
            os.makedirs(os.path.dirname(os.path.join(work, path)) or work, exist_ok=True)
            with open(os.path.join(work, path), "wb") as f:
                f.write(data)
            offset = 0x40 * (k + 1)
            rom[offset:offset + len(data)] = data
            rows.append("%s\t%#x\t%d\t%s\n" % (path, offset, len(data), hashlib.sha1(data).hexdigest()))
        table = os.path.join(work, "table.tsv")
        with open(table, "w") as f:
            f.writelines(rows)
        source = os.path.join(work, "t.c")
        with open(source, "w") as f:
            f.write(transform_c(SELF_TEST_C, Assets(table, work)))
            f.write("const unsigned char rom[] = {%s};\n" % ",".join(str(b) for b in rom))
        assembly = subprocess.run([os.environ.get("CC", "cc"), "-O2", "-fPIC", "-S", "-o", "-", source],
                                  check=True, capture_output=True, text=True).stdout
        if re.search(r"\bs(Gfx|Rows|Flat|Structs)@GOT", assembly):
            sys.stderr.write("romassets: self-test: -fPIC code reaches a static asset through the GOT\n")
            return 1
        program = os.path.join(work, "t")
        subprocess.run([os.environ.get("CC", "cc"), "-O2", "-fPIE", "-pie", "-o", program, source], check=True)
        if subprocess.run([program]).returncode != 0:
            sys.stderr.write("romassets: self-test: a filled object reads back wrong\n")
            return 1
        with open(os.path.join(work, "own_assets.txt"), "w") as f:
            f.write("# test\nown.bin\n")
        own = 'static const u16 sOwn[] = INCBIN_U16("own.bin");'
        if transform_c(own, Assets(table, work)) != own:
            sys.stderr.write("romassets: self-test: rewrote an INC of an own file\n")
            return 1
        for bad in ("static const u16 x[][4] = { 1, INCBIN_U16(\"a.bin\") };",
                    "static const u16 x[] = { INCBIN_U16(\"c.bin\") };"):
            try:
                transform_c(bad, Assets(table, work))
            except IncbinError:
                continue
            sys.stderr.write("romassets: self-test: accepted %s\n" % bad)
            return 1
    print("romassets: self-test passed")
    return 0


def main(argv):
    if argv[1:] == ["--self-test"]:
        return self_test()
    try:
        if len(argv) == 5 and argv[1] == "c":
            assets = Assets(argv[2], argv[3])
            with open(argv[4], encoding="utf-8", errors="surrogateescape") as f:
                text = f.read()
            new = transform_c(text, assets)
            with open(argv[4], "w", encoding="utf-8", errors="surrogateescape") as f:
                f.write(new)
            return 0
        if len(argv) == 4 and argv[1] == "asm":
            assets = Assets(argv[2], argv[3])
            sys.stdout.writelines(transform_asm(sys.stdin, assets))
            return 0
    except (IncbinError, OSError) as error:
        sys.stderr.write("romassets: %s%s\n" % (argv[4] + ": " if argv[1] == "c" and len(argv) > 4 else "", error))
        return 1
    sys.stderr.write(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
