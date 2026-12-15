#!/usr/bin/env python3
"""Which bytes of a binary are Nintendo content (docs/DISTRIBUTION.md, D0).

    leak-check.py TARGET --pret PRET [--fail-on-incbin] [--fail-on-songs]
    leak-check.py TARGET --rom ROM [--table TSV] [--elf ELF]

TARGET is an NRO or an ELF (an ELF is read section by section: the
allocated sections with contents). A byte of TARGET is content when it lies
in a run of at least 64 bytes equal to a run of a reference file:

  --pret  the reference is pret's asset files in a build copy: every file an
          INCBIN, INCGFX or .incbin names (tools/dist/incbin.py) and
          the other binary assets under graphics/, data/ and sound/. Needs no
          ROM, so CI runs it. --fail-on-incbin exits 1 when any byte equals
          an INCBIN'd file's (the from-ROM build must carry none).
          --fail-on-songs also checks mid2agb sequences with GBA and native
          branch operands, including complete sequences below 64 bytes.
  --rom   the reference is the whole ROM, so songs, text and tables count
          too. A ROM range the asset table lists (platform/dist/rom_assets.tsv,
          when there is one) takes that file's category; anything else takes a category from the
          name of the ELF symbol holding the target byte (--elf, or TARGET when
          it is an ELF; an NRO's offsets are its ELF's addresses).

Runs are found from 32-byte anchors: each reference file's 32-byte blocks at
offsets that are multiples of 32 are indexed, every offset of the target is
looked up, and a hit is extended both ways byte by byte. Any common run of 63
bytes or more holds an aligned block, so no run of 64 is missed. An anchor
block that ordinary code and tables hold too (fewer than 4 distinct bytes,
mostly one value, or a progression such as a run of tile numbers, which
equals a counting table) is not indexed, so long runs of such bytes are found only from their
neighbours. A file shorter than 64 bytes (most palettes) is found only in
--rom mode, where neighbouring files make one run.
"""

import hashlib
import os
import re
import struct
import sys
from bisect import bisect_right

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from incbin import load_own_assets, load_table, site_files  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
BLOCK = 32
MIN_RUN = 64
ASSET_DIRS = ("graphics", "data", "sound", "build/assets")
ASSET_EXTENSIONS = re.compile(r"\.(1bpp|2bpp|4bpp|8bpp|gbapal|lz|rl|smol|bin|pcm|gba|fwjpnfont|latfont|hwjpnfont)$")
CATEGORIES = ("graphics", "palettes", "tilemaps", "tilesets", "map layouts and blocks",
              "sound samples and cries", "songs", "text", "other")


def path_category(path):
    p = path.lower()
    if "direct_sound_samples" in p or "programmable_wave" in p or "/cries/" in p:
        return "sound samples and cries"
    if p.startswith("data/layouts/"):
        return "map layouts and blocks"
    if "tilesets/" in p:
        return "tilesets"
    if ".gbapal" in p or p.endswith(".pal"):
        return "palettes"
    if re.search(r"\.[1248]bpp", p) or "font" in p:
        return "graphics"
    if p.startswith(("graphics/", "build/assets/graphics/")) and ".bin" in p:
        return "tilemaps"
    return "other"


SONG_SYMBOL = re.compile(r"^(mus_|se_|ph_|gSongTable$|gMPlayTable$|voicegroup|gKeySplitTable|gCgbScaleTable|"
                         r"gCgbFreqTable|gScaleTable|gFreqTable|gClockTable|gPokemonCrySong)", re.I)
TEXT_SYMBOL = re.compile(r"(Text|String|Names?\b|Names?_|Desc|Message|Msg)", re.I)


def symbol_category(name):
    if name is None:
        return "other"
    if name.startswith("__rsym."):
        name = name.rsplit(".", 1)[-1]
    if SONG_SYMBOL.search(name):
        return "songs"
    if TEXT_SYMBOL.search(name):
        return "text"
    return "other"


# ---------------------------------------------------------------------------
# Targets
# ---------------------------------------------------------------------------

class Elf:
    """The allocated sections and the symbols of a little-endian ELF64."""

    def __init__(self, path):
        with open(path, "rb") as f:
            self.data = f.read()
        d = self.data
        if d[:4] != b"\x7fELF" or d[4] != 2 or d[5] != 1:
            raise SystemExit("leak-check: %s is not a little-endian ELF64" % path)
        shoff, = struct.unpack_from("<Q", d, 0x28)
        shentsize, shnum, shstrndx = struct.unpack_from("<HHH", d, 0x3A)
        self.sections = [struct.unpack_from("<IIQQQQIIQQ", d, shoff + i * shentsize) for i in range(shnum)]
        names = self.sections[shstrndx]

        def string(table, offset):
            start = table[4] + offset
            return d[start:d.index(b"\0", start)].decode(errors="replace")

        self.names = [string(names, s[0]) for s in self.sections]
        self.symbols = []
        for s in self.sections:
            if s[1] != 2:  # SHT_SYMTAB
                continue
            strtab = self.sections[s[6]]
            for i in range(s[5] // 24):
                name, info, _, shndx, value, size = struct.unpack_from("<IBBHQQ", d, s[4] + i * 24)
                kind = info & 0xF
                if shndx == 0 or shndx >= 0xFF00 or kind in (3, 4) or not name:  # SECTION, FILE
                    continue
                label = string(strtab, name)
                if label.startswith(("$", ".L")):
                    continue
                self.symbols.append((value, label))
        self.symbols.sort()
        self.symbol_addresses = [a for a, _ in self.symbols]

    def chunks(self):
        """(address, bytes) of each allocated section with contents."""
        for name, s in zip(self.names, self.sections):
            sh_type, flags, addr, offset, size = s[1], s[2], s[3], s[4], s[5]
            if flags & 2 and sh_type != 8 and size:  # SHF_ALLOC, not NOBITS
                yield addr, self.data[offset:offset + size], name

    def symbol_at(self, address):
        """(the symbol at or before address, the next symbol's address)"""
        i = bisect_right(self.symbol_addresses, address)
        following = self.symbol_addresses[i] if i < len(self.symbols) else 1 << 64
        return (self.symbols[i - 1][1] if i > 0 else None), following


def target_chunks(path):
    with open(path, "rb") as f:
        head = f.read(4)
    if head == b"\x7fELF":
        elf = Elf(path)
        return list(elf.chunks()), elf
    with open(path, "rb") as f:
        return [(0, f.read(), "file")], None


# ---------------------------------------------------------------------------
# References
# ---------------------------------------------------------------------------

def pret_references(pret):
    """[(path, bytes, is an INCBIN'd file)]"""
    # The port's own files (platform/dist/own_assets.txt) stay compiled in.
    incbin = {path for _, path in site_files(pret)} - load_own_assets(
        os.path.join(ROOT, "platform", "dist", "own_assets.txt"))
    paths = set(incbin)
    for top in ASSET_DIRS:
        for directory, _, names in os.walk(os.path.join(pret, top)):
            for n in names:
                if ASSET_EXTENSIONS.search(n):
                    paths.add(os.path.relpath(os.path.join(directory, n), pret))
    refs = []
    for path in sorted(paths):
        full = os.path.join(pret, path)
        if os.path.isfile(full):
            with open(full, "rb") as f:
                refs.append((path, f.read(), path in incbin))
    return refs


def informative(block):
    """False for a block that ordinary code and tables also hold: fewer than
    4 distinct bytes, one byte value in more than 3/4 of it, or 8-, 16- or
    32-bit values in a progression (at most two distinct steps: a run of
    tile numbers, a counting table)."""
    if len(set(block)) < 4 or max(block.count(b) for b in set(block)) > len(block) * 3 // 4:
        return False
    for unit in (1, 2, 4):
        values = [int.from_bytes(block[k:k + unit], "little") for k in range(0, len(block), unit)]
        mask = (1 << (8 * unit)) - 1
        if len({(b - a) & mask for a, b in zip(values, values[1:])}) <= 2:
            return False
    return True


def build_index(refs):
    index = {}
    for number, (_, data, _) in enumerate(refs):
        for offset in range(0, len(data) - BLOCK + 1, BLOCK):
            block = data[offset:offset + BLOCK]
            if block not in index and informative(block):
                index[block] = (number, offset)
    return index


def find_runs(target, refs, index):
    """[(start, end, reference number, reference start)] of the common runs
    of at least MIN_RUN bytes, left to right, not overlapping."""
    runs = []
    n = len(target)
    i = 0
    get = index.get
    while i <= n - BLOCK:
        hit = get(target[i:i + BLOCK])
        if hit is None:
            i += 1
            continue
        number, offset = hit
        ref = refs[number][1]
        left = 0
        while i - left > 0 and offset - left > 0 and target[i - left - 1] == ref[offset - left - 1]:
            left += 1
        right = BLOCK
        while i + right < n and offset + right < len(ref) and target[i + right] == ref[offset + right]:
            right += 1
        start, end = i - left, i + right
        if end - start >= MIN_RUN:
            if runs and start < runs[-1][1]:
                start = runs[-1][1]  # counted with the run before
            runs.append((start, end, number, offset - (i - start)))
            i = end
        else:
            i += 1
    return runs


# ---------------------------------------------------------------------------

def song_leaks(pret, chunks):
    """Check separately so a shared INCBIN anchor cannot hide a song.
    Native headers have link-time pointers. Match the tracks up to the
    header and also check the entire GBA object, including its header."""
    from romsongs import checked_songs

    refs, complete = [], set()
    for song, _, _, gba in checked_songs(pret):
        for data in (song.tracks, bytes(gba)):
            if len(data) >= MIN_RUN:
                refs.append((song.name, data, False))
            if data:
                complete.add(data)
    index = build_index(refs)
    total = 0
    for _, data, _ in chunks:
        matches = [(a, b) for a, b, _, _ in find_runs(data, refs, index)]
        # Two versions of a song often share an anchor but diverge at
        # the next branch. Also match whole sequences directly so neither
        # a colliding anchor nor the minimum run length hides a copy.
        for seq in complete:
            pos = data.find(seq)
            while pos >= 0:
                matches.append((pos, pos + len(seq)))
                pos = data.find(seq, pos + 1)
        # Short effects can occur in longer sequences. Count the union.
        end = 0
        for a, b in sorted(matches):
            total += max(0, b - max(a, end))
            end = max(end, b)
    return total


def report(totals, total_size, title):
    print(title)
    whole = sum(totals.values())
    for category in CATEGORIES:
        if totals.get(category):
            print("  %-26s %12d bytes" % (category, totals[category]))
    print("  %-26s %12d bytes (%.1f%% of %d)" % ("total", whole, 100.0 * whole / max(total_size, 1), total_size))


def main(argv):
    args = argv[1:]
    opts = {}
    flags = set()
    rest = []
    while args:
        a = args.pop(0)
        if a in ("--pret", "--rom", "--table", "--elf", "--top"):
            opts[a] = args.pop(0)
        elif a in ("--fail-on-incbin", "--fail-on-songs"):
            flags.add(a)
        else:
            rest.append(a)
    if len(rest) != 1 or ("--pret" in opts) == ("--rom" in opts) or (flags and "--pret" not in opts):
        sys.stderr.write(__doc__)
        return 2
    chunks, elf = target_chunks(rest[0])
    total_size = sum(len(c) for _, c, _ in chunks)
    top = int(opts.get("--top", "0"))

    if "--pret" in opts:
        refs = pret_references(opts["--pret"])
        index = build_index(refs)
        totals, incbin_bytes, per_file = {}, 0, {}
        for address, data, _ in chunks:
            for start, end, number, _ in find_runs(data, refs, index):
                path, _, is_incbin = refs[number]
                category = path_category(path)
                totals[category] = totals.get(category, 0) + end - start
                per_file[path] = per_file.get(path, 0) + end - start
                if is_incbin:
                    incbin_bytes += end - start
        report(totals, total_size, "%s: bytes equal to pret's asset files (%d files, runs of %d+ bytes)"
               % (rest[0], len(refs), MIN_RUN))
        print("  %-26s %12d bytes" % ("of them INCBIN'd files", incbin_bytes))
        for path, size in sorted(per_file.items(), key=lambda kv: -kv[1])[:top]:
            print("    %10d  %s" % (size, path))
        failed = False
        if "--fail-on-songs" in flags:
            songs = song_leaks(opts["--pret"], chunks)
            print("  %-26s %12d bytes" % ("m4a sequences", songs))
            if songs:
                print("leak-check: FAIL: %d bytes of song data are in %s" % (songs, rest[0]))
                failed = True
        if "--fail-on-incbin" in flags and incbin_bytes:
            print("leak-check: FAIL: %d bytes of INCBIN'd files are in %s" % (incbin_bytes, rest[0]))
            failed = True
        return int(failed)

    with open(opts["--rom"], "rb") as f:
        rom = f.read()
    with open(os.path.join(ROOT, "third_party", "pokeemerald", "rom.sha1")) as f:
        if hashlib.sha1(rom).hexdigest() != f.read().split()[0]:
            sys.stderr.write("leak-check: %s is not the USA ROM\n" % opts["--rom"])
            return 1
    table_path = opts.get("--table", os.path.join(ROOT, "platform", "dist", "rom_assets.tsv"))
    table = load_table(table_path) if os.path.exists(table_path) or "--table" in opts else {}
    ranges = sorted((offset, offset + size, path) for path, (offset, size, _) in table.items())
    starts = [r[0] for r in ranges]
    if "--elf" in opts:
        elf = Elf(opts["--elf"])
    refs = [("ROM", rom, False)]
    index = build_index(refs)
    # A table file's bytes found at another ROM offset (a duplicate) are
    # still that file's: its aligned blocks name it wherever they are.
    content = {}
    for offset, end, path in ranges:
        for k in range(offset, end - BLOCK + 1, BLOCK):
            block = rom[k:k + BLOCK]
            if informative(block):
                content.setdefault(block, path)
    totals, per_symbol = {}, {}
    for address, data, _ in chunks:
        for start, end, _, rom_start in find_runs(data, refs, index):
            # Split the run at the asset table's ranges.
            pos = start
            while pos < end:
                rom_pos = rom_start + pos - start
                k = bisect_right(starts, rom_pos) - 1
                if k >= 0 and ranges[k][0] <= rom_pos < ranges[k][1]:
                    step = min(end - pos, ranges[k][1] - rom_pos)
                    category = path_category(ranges[k][2])
                    key = "INCBIN " + ranges[k][2]
                else:
                    nxt = ranges[k + 1][0] if k + 1 < len(ranges) else len(rom)
                    step = max(1, min(end - pos, nxt - rom_pos))
                    symbol, following = elf.symbol_at(address + pos) if elf else (None, 1 << 64)
                    step = max(1, min(step, following - (address + pos)))
                    path = next((content[data[q:q + BLOCK]] for q in range(pos, pos + step - BLOCK + 1)
                                 if data[q:q + BLOCK] in content), None)
                    if path:
                        category, key = path_category(path), "INCBIN " + path
                    else:
                        category, key = symbol_category(symbol), symbol or "?"
                totals[category] = totals.get(category, 0) + step
                per_symbol[key] = per_symbol.get(key, 0) + step
                pos += step
    report(totals, total_size, "%s: bytes equal to the ROM (runs of %d+ bytes)" % (rest[0], MIN_RUN))
    incbin = sum(v for k, v in per_symbol.items() if k.startswith("INCBIN "))
    print("  %-26s %12d bytes" % ("of them INCBIN'd files", incbin))
    for key, size in sorted(per_symbol.items(), key=lambda kv: -kv[1])[:top]:
        print("    %10d  %s" % (size, key))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
