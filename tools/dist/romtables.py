#!/usr/bin/env python3
"""D4: pret's data tables from the player's ROM (docs/DISTRIBUTION.md, D4).

After D1-D3 the NRO still carried pret's tables that keep the GBA layout
(learnsets, experience curves, egg moves, coordinates, script operands,
map warps, ...): bytes equal to the ROM's. This tool finds them in the
compiled objects, and the from-ROM build loads them from the verified ROM
at boot, through D1's registry. The structs that hold native pointers
(species info, moves, items, trainers, ...) are code-like and stay compiled;
only their pointer-free byte ranges that equal the ROM are loaded.

    romtables.py table OBJDIR ROM [OUT]   find the ranges in a build's pret objects
    romtables.py has SOURCE               exit 0 when SOURCE has rows (tools/pretcc)
    romtables.py asm [--c] SOURCE         filter assembly, stdin to stdout
    romtables.py obj SOURCE OBJ           verify, zero and expose an assembled object
    romtables.py --self-test

The table, platform/dist/rom_tables.tsv, holds one row per range: the pret
source, the symbol (an object or a data label) and the byte offset in it,
the size, the ROM offset and the SHA-1; never ROM bytes. A range never
covers a relocation, so its bytes are the same at any load address.

Build (ESMERALDA_ROM_TABLE set, as for D1): a C source with rows is compiled
to assembly (`-S`), and `asm` appends one registry entry per range
({dst, rom_offset, size} in section romasset_sites, D1's format) that names
the symbol plus the offset; data assembly gets the same lines. After
assembly, `obj` checks each range against the object (symbol, bounds, no
relocation, size, SHA-1: a row that does not describe this build fails it),
writes zeros over the bytes and renames a read-only section that holds a
range to a writable one, so the boot copy (platform/rom_assets.c) may write
it. Nothing else in the object moves: section anchors and relocations stay
valid. The compiler saw the real values, so a read it folded is still right.
`obj` also writes OBJ.romtables, the original bytes of each range, for the
CI leak check (tools/dist/leak-check.py --fail-on-tables); it stays in the
build tree.

`table` merges the rows in OUT (kept when the objects already hold zeros
there, as in a build that loads them) with the ranges it finds: every
relocation-free run of 64+ bytes equal to the ROM (leak-check.py's anchors),
and every whole data symbol of 16+ informative bytes found in the ROM.
"""

import hashlib
import importlib.util
import os
import re
import struct
import subprocess
import sys
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
TABLE = ROOT / "platform/dist/rom_tables.tsv"
SITE_SECTION = "romasset_sites"
WRITABLE = ".data.romtable"
MIN_SYMBOL = 16
# Objects platform files replace at link time (CMakeLists.txt PRET_REPLACED_REGEX).
REPLACED = re.compile(r"(?:^|/)(agb_flash|agb_flash_1m|agb_flash_mx|agb_flash_le|siirtc)(?:\.c)?\.o$")

SHF_WRITE, SHF_ALLOC, SHF_EXECINSTR = 1, 2, 4
SHT_PROGBITS, SHT_SYMTAB, SHT_RELA, SHT_NOBITS = 1, 2, 4, 8
STT_NOTYPE, STT_OBJECT, STT_FUNC = 0, 1, 2
# Bytes a data relocation writes, by machine and type; any other type in a
# data section is refused.
RELOC_WIDTH = {
    183: {257: 8, 258: 4, 259: 2, 260: 8, 261: 4, 262: 2},     # AArch64 ABS/PREL 64/32/16
    62: {1: 8, 2: 4, 10: 4, 11: 4, 12: 2, 13: 2, 14: 1, 15: 1, 24: 8},  # x86-64
}


class TableError(Exception):
    pass


# ---------------------------------------------------------------------------
# The table
# ---------------------------------------------------------------------------

def load(path=TABLE):
    """{source: [(symbol, offset, size, rom_offset, sha1)]}"""
    rows = {}
    if not Path(path).exists():
        return rows
    for number, line in enumerate(Path(path).read_text().splitlines(), 1):
        if not line or line.startswith("#"):
            continue
        fields = line.split("\t")
        if len(fields) != 6:
            raise TableError(f"{path}:{number}: expected source, symbol, offset, size, rom_offset, sha1")
        source, symbol, offset, size, rom, sha1 = fields
        rows.setdefault(source, []).append((symbol, int(offset), int(size), int(rom, 0), sha1))
    return rows


def write(rows, path, rom_sha1):
    with open(path, "w") as f:
        f.write(f"# Pret's data tables in Pokemon Emerald (USA), sha1 {rom_sha1}. tools/dist/romtables.py\n")
        f.write("# Offsets, sizes and hashes only: no ROM bytes.\n")
        f.write("# source\tsymbol\toffset\tsize\trom_offset\tsha1\n")
        for source in sorted(rows):
            for symbol, offset, size, rom, sha1 in sorted(rows[source]):
                f.write(f"{source}\t{symbol}\t{offset}\t{size}\t{rom:#08x}\t{sha1}\n")


def source_of(obj):
    """The pret source an object came from: src/x.c or data/x.s."""
    p = str(obj)
    name = os.path.basename(p)
    if "/data/" in p or p.startswith("data/"):
        return "data/" + name[:-2] + ".s"
    stem = name[:-2]
    return "src/" + (stem if stem.endswith(".c") else stem + ".c")


# ---------------------------------------------------------------------------
# Relocatable ELF64 objects
# ---------------------------------------------------------------------------

class Object:
    def __init__(self, path):
        self.path = path
        self.data = bytearray(Path(path).read_bytes())
        d = self.data
        if d[:4] != b"\x7fELF" or d[4] != 2 or d[5] != 1 or struct.unpack_from("<H", d, 16)[0] != 1:
            raise TableError(f"{path}: not a little-endian ELF64 relocatable object")
        self.machine, = struct.unpack_from("<H", d, 18)
        shoff, = struct.unpack_from("<Q", d, 0x28)
        shentsize, shnum, shstrndx = struct.unpack_from("<HHH", d, 0x3A)
        self.sections = [struct.unpack_from("<IIQQQQIIQQ", d, shoff + i * shentsize) for i in range(shnum)]
        strtab = self.sections[shstrndx]

        def string(table, offset):
            start = table[4] + offset
            return bytes(d[start:d.index(b"\0", start)]).decode(errors="surrogateescape")

        self.names = [string(strtab, s[0]) for s in self.sections]
        self.symbols = []       # (name, section index, value, size, type)
        self.relocated = {}     # section index -> [(start, end)]
        self.raw_symbols = []   # (section index, value) by symbol index
        self.site_relocs = {}   # offset in romasset_sites -> (symbol index, addend)
        for index, s in enumerate(self.sections):
            if s[1] == SHT_SYMTAB:
                names = self.sections[s[6]]
                for i in range(s[5] // 24):
                    name, info, _, shndx, value, size = struct.unpack_from("<IBBHQQ", d, s[4] + i * 24)
                    self.raw_symbols.append((shndx, value))
                    kind = info & 0xF
                    if not name or shndx == 0 or shndx >= 0xFF00 or kind not in (STT_NOTYPE, STT_OBJECT, STT_FUNC):
                        continue
                    label = string(names, name)
                    if label.startswith(("$", ".L", "__rsym.")):
                        continue  # mapping symbols, assembler locals, replay aliases
                    self.symbols.append((label, shndx, value, size, kind))
            elif s[1] == SHT_RELA:
                widths = RELOC_WIDTH.get(self.machine, {})
                spans = self.relocated.setdefault(s[7], [])
                for i in range(s[5] // 24):
                    offset, info, addend = struct.unpack_from("<QQq", d, s[4] + i * 24)
                    kind = info & 0xFFFFFFFF
                    if self.names[s[7]] == SITE_SECTION:
                        self.site_relocs[offset] = (info >> 32, addend)
                    target = self.sections[s[7]]
                    if not target[2] & SHF_EXECINSTR and kind not in widths:
                        raise TableError(f"{path}: relocation type {kind} in {self.names[s[7]]}")
                    spans.append((offset, offset + widths.get(kind, 4)))
        for spans in self.relocated.values():
            spans.sort()
        self.by_name = {}
        for symbol in self.symbols:
            self.by_name.setdefault(symbol[0], []).append(symbol)

    def sites(self):
        """(section index, start, end, rom offset, size) of each registry
        entry in the object: the ranges D1-D4 fill at boot."""
        for index, name in enumerate(self.names):
            if name != SITE_SECTION:
                continue
            for k, (_, rom_offset, size) in enumerate(struct.iter_unpack("<QII", self.contents(index))):
                if not size:
                    continue
                symbol, addend = self.site_relocs[k * 16]
                shndx, value = self.raw_symbols[symbol]
                yield shndx, value + addend, value + addend + size, rom_offset, size

    def data_sections(self):
        """Indices of allocated sections with contents that hold no code."""
        for index, (s, name) in enumerate(zip(self.sections, self.names)):
            if s[1] == SHT_PROGBITS and s[2] & SHF_ALLOC and not s[2] & SHF_EXECINSTR and s[5] \
                    and name not in (SITE_SECTION, "romsong_sites"):
                yield index

    def contents(self, index):
        s = self.sections[index]
        return bytes(self.data[s[4]:s[4] + s[5]])

    def free_segments(self, index):
        """Maximal [start, end) ranges of a section that no relocation writes."""
        size = self.sections[index][5]
        pos = 0
        for a, b in self.relocated.get(index, ()):
            if a > pos:
                yield pos, a
            pos = max(pos, b)
        if pos < size:
            yield pos, size

    def touches_relocation(self, index, start, end):
        return any(a < end and start < b for a, b in self.relocated.get(index, ()))

    def anchors(self, index):
        """(start, end, name) of each symbol in a section: a sized object's
        own extent, a label's up to the next symbol."""
        here = sorted((v, -size, name, size) for name, shndx, v, size, _ in self.symbols if shndx == index)
        out = []
        end_of_section = self.sections[index][5]
        for k, (v, _, name, size) in enumerate(here):
            nxt = next((w for w, _, _, _ in here[k + 1:] if w > v), end_of_section)
            out.append((v, v + size if size else nxt, name))
        return out

    def symbol(self, name):
        found = self.by_name.get(name, [])
        if len(found) != 1:
            return None
        return found[0]


def owner(anchors, pos):
    """The anchor that a byte at pos belongs to: the innermost sized symbol
    holding it, or the label before it."""
    best = None
    for start, end, name in anchors:
        if start <= pos < end and (best is None or start >= best[0]):
            best = (start, end, name)
    if best is None:
        before = [a for a in anchors if a[0] <= pos]
        best = max(before) if before else None
    return best


# ---------------------------------------------------------------------------
# The generator
# ---------------------------------------------------------------------------

def leak_check():
    spec = importlib.util.spec_from_file_location("leak_check", ROOT / "tools/dist/leak-check.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def pret_objects(objdir):
    objdir = Path(objdir)
    found = sorted(objdir.glob("CMakeFiles/pret_game.dir/**/src/*.o")) + sorted(objdir.glob("data/*.o"))
    return [o for o in found if not REPLACED.search(str(o)) and o.name != "rom_songs.o"]




def subtract(span, spans):
    """Parts of span [a, b) outside the sorted spans."""
    a, b = span
    for x, y in sorted(spans):
        if y <= a or x >= b:
            continue
        if x > a:
            yield a, x
        a = max(a, y)
    if a < b:
        yield a, b


class Scan:
    """One object's rows while the generator finds them."""

    def __init__(self, path, strings, counts, orphans):
        self.obj = Object(path)
        self.path = path
        self.source = source_of(path)
        self.rows = set()
        self.taken = {}  # section index -> [(start, end)] already in a row
        self.strings, self.counts, self.orphans = strings, counts, orphans

    def free(self, sec, a, b):
        return not any(x < b and a < y for x, y in self.taken.get(sec, []))

    def keep(self, old):
        """Rows a loading build has zeroed: keep the ones that still fit.
        Bytes another registry entry fills (D1-D3) are never in a row."""
        mine = {(rom_offset, size) for _, _, size, rom_offset, _ in old}
        for sec, start, end, rom_offset, size in self.obj.sites():
            if (rom_offset, size) not in mine:
                self.taken.setdefault(sec, []).append((start, end))
        for symbol, offset, size, rom_offset, sha1 in old:
            sym = self.obj.symbol(symbol)
            if sym is None:
                continue
            start = sym[2] + offset
            if not self.free(sym[1], start, start + size):
                continue  # over a D1-D3 destination: found again, trimmed
            if any(self.obj.contents(sym[1])[start:start + size]):
                continue  # compiled in: found again if it still matches
            self.rows.add((symbol, offset, size, rom_offset, sha1))
            self.taken.setdefault(sym[1], []).append((start, start + size))
            self.counts["kept"] += 1

    def add(self, sec, a, b, rom_offset, kind):
        data = self.obj.contents(sec)
        anchors = self.obj.anchors(sec)
        pos = a
        while pos < b:
            anchor = owner(anchors, pos)
            if anchor is None:
                self.orphans.append((self.source, self.obj.names[sec], pos, b - pos))
                return
            nxt = min([s for s, _, _ in anchors if pos < s < b] + [b])
            piece = data[pos:nxt]
            digest = hashlib.sha1(piece).hexdigest()
            # A Portuguese literal equal to an English string is the port's
            # own text, which D3's check budgets.
            if digest not in self.strings:
                self.rows.add((anchor[2], pos - anchor[0], nxt - pos, rom_offset + pos - a, digest))
                self.taken.setdefault(sec, []).append((pos, nxt))
                self.counts[kind] += nxt - pos
            pos = nxt

    def find(self, rom, refs, rom_index, lc):
        """Runs of 64+ bytes equal to the ROM, and whole symbols of 16+."""
        obj = self.obj
        for sec in obj.data_sections():
            data = obj.contents(sec)
            for a, b in obj.free_segments(sec):
                if b - a < lc.MIN_RUN:
                    continue
                for start, end, _, rom_start in lc.find_runs(data[a:b], refs, rom_index):
                    for x, y in list(subtract((a + start, a + end), self.taken.get(sec, []))):
                        self.add(sec, x, y, rom_start + x - (a + start), "runs")
            for start, end, _ in obj.anchors(sec):
                piece = data[start:end]
                if end - start < MIN_SYMBOL or obj.touches_relocation(sec, start, end) \
                        or not self.free(sec, start, end) or not lc.informative(piece):
                    continue
                pos = rom.find(piece)
                if pos >= 0:
                    self.add(sec, start, end, pos, "symbols")

    def copies(self, prefixes, width):
        """Other occurrences of a row's bytes (16+ informative), as the
        leak check's whole-range scan finds them."""
        found = 0
        for sec in self.obj.data_sections():
            data = self.obj.contents(sec)
            for a, b in self.obj.free_segments(sec):
                for i in range(a, b - width + 1):
                    for rom_offset, piece in prefixes.get(data[i:i + width], ()):
                        end = i + len(piece)
                        if end <= b and data.startswith(piece, i) and self.free(sec, i, end):
                            self.add(sec, i, end, rom_offset, "copies")
                            found += 1
        return found


def table(objdir, rom_path, out):
    rom = Path(rom_path).read_bytes()
    rom_sha1 = hashlib.sha1(rom).hexdigest()
    if rom_sha1 != (ROOT / "third_party/pokeemerald/rom.sha1").read_text().split()[0]:
        raise TableError(f"{rom_path} is not the USA ROM")
    lc = leak_check()
    refs = [("ROM", rom, False)]
    rom_index = lc.build_index(refs)
    old = load(out)
    strings = {line.split("\t")[0] for line in (ROOT / "platform/dist/rom_text.tsv").read_text().splitlines()
               if not line.startswith("#")}
    paths = pret_objects(objdir)
    if not paths:
        raise TableError(f"no pret objects under {objdir}")
    counts = {"kept": 0, "runs": 0, "symbols": 0, "copies": 0}
    orphans = []
    scans = [Scan(path, strings, counts, orphans) for path in paths]
    if len({s.source for s in scans}) != len(scans):
        raise TableError("two objects for one source")
    for scan in scans:
        scan.keep(old.get(scan.source, ()))
        scan.find(rom, refs, rom_index, lc)
    width, seen = 8, set()
    while True:
        prefixes = {}
        for scan in scans:
            for _, _, size, rom_offset, _ in scan.rows:
                piece = rom[rom_offset:rom_offset + size]
                if size >= MIN_SYMBOL and piece not in seen and lc.informative(piece):
                    seen.add(piece)
                    prefixes.setdefault(piece[:width], []).append((rom_offset, piece))
        if not prefixes or not sum(scan.copies(prefixes, width) for scan in scans):
            break
    rows = {scan.source: scan.rows for scan in scans if scan.rows}
    for source, found in rows.items():
        for symbol, offset, size, rom_offset, sha1 in found:
            if hashlib.sha1(rom[rom_offset:rom_offset + size]).hexdigest() != sha1:
                raise TableError(f"{source}: {symbol}+{offset}: the ROM's bytes differ")
    write(rows, out, rom_sha1)
    for source, section, pos, size in orphans:
        print(f"romtables: no symbol: {source} {section}+{pos:#x}, {size} bytes", file=sys.stderr)
    total = sum(r[2] for v in rows.values() for r in v)
    print(f"romtables: {sum(len(v) for v in rows.values())} ranges, {total} bytes in {len(rows)} sources "
          f"({len(paths)} objects); new: {counts['runs']} bytes in 64+ byte runs, "
          f"{counts['symbols']} in whole symbols, {counts['copies']} in copies; "
          f"kept {counts['kept']} rows -> {out}")


# ---------------------------------------------------------------------------
# The build
# ---------------------------------------------------------------------------

# A label, or an alias GCC defines for an object it merged with an equal one.
LABEL = re.compile(r"^(?:([A-Za-z_.$][\w.$]*):|\s*\.(?:set|equ)\s+([A-Za-z_.$][\w.$]*)\s*,)")


def filter_asm(rows, lines, c_mode):
    """lines plus one registry entry per row. In C, the compiler may drop an
    unused object, so only the labels it emitted get an entry."""
    out = list(lines)
    if c_mode:
        labels = {m[1] or m[2] for line in out if (m := LABEL.match(line))}
        rows = [r for r in rows if r[0] in labels]
    if rows:
        out.append('\t.pushsection %s, "aw", @progbits\n\t.balign 16\n' % SITE_SECTION)
        for symbol, offset, size, rom_offset, _ in rows:
            out.append(f"\t.quad {symbol} + {offset}\n\t.4byte {rom_offset:#x}, {size}\n")
        out.append("\t.popsection\n")
    return out


def writable_name(name):
    return WRITABLE + "_" + name.strip(".").replace(".", "_")


def process(rows, obj_path, objcopy, c_mode):
    """Check, zero and expose the rows' ranges in an assembled object."""
    obj = Object(obj_path)
    ranges, rename = [], set()
    sites = list(obj.sites())
    for symbol, offset, size, rom_offset, sha1 in rows:
        sym = obj.symbol(symbol)
        if sym is None:
            if c_mode and symbol not in obj.by_name:
                continue  # not emitted, and filter_asm gave it no entry
            raise TableError(f"{obj_path}: no single symbol {symbol}")
        _, sec, value, _, _ = sym
        s = obj.sections[sec]
        start = value + offset
        name = obj.names[sec]
        if s[1] != SHT_PROGBITS or not s[2] & SHF_ALLOC or s[2] & SHF_EXECINSTR or start + size > s[5]:
            raise TableError(f"{obj_path}: {symbol}+{offset} ({size} bytes) is not in a data section")
        if obj.touches_relocation(sec, start, start + size):
            raise TableError(f"{obj_path}: {symbol}+{offset} ({size} bytes) holds a relocation")
        if any(i == sec and a < start + size and start < b and (r, n) != (rom_offset, size)
               for i, a, b, r, n in sites):
            raise TableError(f"{obj_path}: {symbol}+{offset} ({size} bytes) overlaps another ROM copy")
        piece = bytes(obj.data[s[4] + start:s[4] + start + size])
        if hashlib.sha1(piece).hexdigest() != sha1:
            raise TableError(f"{obj_path}: {symbol}+{offset} ({size} bytes) differs from {TABLE.name}: "
                             "a patch changed it; rerun tools/dist/romtables.py table after deleting its rows")
        ranges.append((s[4] + start, piece, rom_offset))
        if not s[2] & SHF_WRITE or name.startswith(".data.rel.ro"):
            rename.add(name)
    # Every zeroed range must have its registry entry, or it would stay zero.
    entries = Counter()
    for index, name in enumerate(obj.names):
        if name == SITE_SECTION:
            entries.update((rom, size) for _, rom, size in struct.iter_unpack("<QII", obj.contents(index)))
    missing = Counter((rom_offset, len(piece)) for _, piece, rom_offset in ranges) - entries
    if missing:
        raise TableError(f"{obj_path}: {sum(missing.values())} ranges have no registry entry")
    blobs = bytearray()
    for at, piece, rom_offset in ranges:
        obj.data[at:at + len(piece)] = bytes(len(piece))
        blobs += struct.pack("<II", rom_offset, len(piece)) + piece
    side = Path(str(obj_path) + ".romtables")
    if not ranges:
        side.unlink(missing_ok=True)
        return 0
    Path(obj_path).write_bytes(obj.data)
    side.write_bytes(blobs)
    if rename:
        args = [f"--rename-section={n}={writable_name(n)},alloc,load,contents,data" for n in sorted(rename)]
        subprocess.run([objcopy, *args, str(obj_path)], check=True)
    return len(ranges)


def read_blobs(path):
    """[(rom offset, original bytes)] of an OBJ.romtables file."""
    data = Path(path).read_bytes()
    out, pos = [], 0
    while pos < len(data):
        rom_offset, size = struct.unpack_from("<II", data, pos)
        out.append((rom_offset, data[pos + 8:pos + 8 + size]))
        pos += 8 + size
    return out


# ---------------------------------------------------------------------------
# Self-test: a table, a struct with a pointer, a label in assembly
# ---------------------------------------------------------------------------

SELF_TEST_C = r"""
struct Mixed { const char *name; unsigned short stats[12]; };
static const unsigned short sTable[24] = {101,202,303,404,505,606,707,808,909,1010,1111,1212,
                                          1313,1414,1515,1616,1717,1818,1919,2020,2121,2222,2323,2424};
const struct Mixed gMixed = {"x", {9,18,27,36,45,54,63,72,81,90,99,108}};
static unsigned char sMutable[20] = {5,1,4,1,5,9,2,6,5,3,5,8,9,7,9,3,2,3,8,4};
/* -fipa-icf makes one of these an alias of the other (.set): it needs its entry too. */
static const unsigned int sTwinA[8] = {7001,7002,7003,7004,7005,7006,7007,7008};
static const unsigned int sTwinB[8] = {7001,7002,7003,7004,7005,7006,7007,7008};
int get(int i) { return sTable[i] + gMixed.stats[i % 12] + sMutable[i % 20]; }
int twins(int i) { return sTwinA[i % 8] - sTwinB[(i + 1) % 8]; }
"""
SELF_TEST_MAIN = r"""
struct site { const void *dst; unsigned int rom_offset, size; };
extern const struct site __start_romasset_sites[], __stop_romasset_sites[];
extern void *memcpy(void *, const void *, unsigned long);
extern const unsigned char rom[];
int get(int i);
int twins(int i);
int main(int argc, char **argv)
{
    int volatile n = argc + 21;
    int before = get(n);
    if (twins(n) != 0 || twins(n + 1) != 0)
        return 1;
    for (const struct site *s = __start_romasset_sites; s < __stop_romasset_sites; s++)
        if (s->size)
            memcpy((void *)s->dst, rom + s->rom_offset, s->size);
    return !(before == 0 && get(n) == 2323 + 99 + 4 && get(1) == 202 + 18 + 1 && twins(n) == -1);
}
"""


def self_test():
    import tempfile
    cc = os.environ.get("CC", "cc")
    objcopy = os.environ.get("PRET_OBJCOPY", "objcopy")
    with tempfile.TemporaryDirectory() as work:
        work = Path(work)
        source = work / "t.c"
        source.write_text(SELF_TEST_C)
        plain = work / "plain.o"
        subprocess.run([cc, "-O2", "-fPIC", "-c", source, "-o", plain], check=True)
        obj = Object(plain)
        rom = bytearray(range(256)) * 2
        rows = []
        twin = "sTwinB" if obj.symbol("sTwinB") else "sTwinA"
        for name, offset, size in (("sTable", 0, 48), ("gMixed", 8, 24), ("sMutable", 0, 20), (twin, 0, 32)):
            _, sec, value, _, _ = obj.symbol(name)
            data = obj.contents(sec)[value + offset:value + offset + size]
            at = 64 + 80 * len(rows)
            rom[at:at + size] = data
            rows.append((name, offset, size, at, hashlib.sha1(data).hexdigest()))
        asm = work / "t.s"
        subprocess.run([cc, "-O2", "-fPIC", "-S", source, "-o", asm], check=True)
        (work / "t2.s").write_text("".join(filter_asm(rows, asm.read_text().splitlines(True), True)))
        out = work / "t.o"
        subprocess.run([cc, "-c", work / "t2.s", "-o", out], check=True)
        if process(rows, out, objcopy, True) != 4:
            sys.stderr.write("romtables: self-test: expected four ranges\n")
            return 1
        zeroed = Object(out)
        for name, offset, size, _, _ in rows:
            _, sec, value, _, _ = zeroed.symbol(name)
            if any(zeroed.contents(sec)[value + offset:value + offset + size]):
                sys.stderr.write(f"romtables: self-test: {name} was not zeroed\n")
                return 1
            if not zeroed.sections[sec][2] & SHF_WRITE:
                sys.stderr.write(f"romtables: self-test: {name} is not writable\n")
                return 1
        main = work / "main.c"
        main.write_text(SELF_TEST_MAIN + "const unsigned char rom[] = {%s};\n" % ",".join(map(str, rom)))
        program = work / "t"
        subprocess.run([cc, "-O2", "-fPIE", "-pie", main, out, "-o", program], check=True)
        if subprocess.run([program]).returncode:
            sys.stderr.write("romtables: self-test: a loaded table reads back wrong\n")
            return 1
        stale = [(n, o, s, r, "0" * 40) for n, o, s, r, _ in rows[:1]]
        subprocess.run([cc, "-c", work / "t2.s", "-o", out], check=True)
        try:
            process(stale, out, objcopy, True)
        except TableError:
            pass
        else:
            sys.stderr.write("romtables: self-test: accepted a stale row\n")
            return 1
        # gMixed's pointer must never be in a range.
        try:
            process([("gMixed", 0, 16, 0, "0" * 40)], out, objcopy, True)
        except TableError as error:
            if "relocation" not in str(error):
                raise
        else:
            sys.stderr.write("romtables: self-test: accepted a range over a pointer\n")
            return 1
    print("romtables: self-test passed")
    return 0


def main(argv):
    args = argv[1:]
    table_path = TABLE
    if len(args) >= 2 and args[0] == "--table":
        table_path = Path(args[1])
        args = args[2:]
    try:
        if args == ["--self-test"]:
            return self_test()
        if len(args) in (3, 4) and args[0] == "table":
            table(args[1], args[2], Path(args[3]) if len(args) == 4 else table_path)
            return 0
        if len(args) == 2 and args[0] == "has":
            return 0 if load(table_path).get(args[1]) else 1
        if args[:1] == ["asm"] and len(args) in (2, 3):
            c_mode = args[1] == "--c"
            rows = load(table_path).get(args[-1], [])
            sys.stdout.writelines(filter_asm(rows, sys.stdin, c_mode))
            return 0
        if args[:1] == ["obj"] and len(args) in (3, 4):
            c_mode = args[1] == "--c"
            rows = load(table_path).get(args[-2], [])
            process(rows, args[-1], os.environ.get("PRET_OBJCOPY", "objcopy"), c_mode)
            return 0
    except (TableError, OSError, subprocess.CalledProcessError) as error:
        sys.stderr.write(f"romtables: {error}\n")
        return 1
    sys.stderr.write(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
