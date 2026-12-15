"""m4a sequences from the verified USA ROM (docs/DISTRIBUTION.md, D2).

    romsongs.py table PRET ROM [OUT]   verify every song and write offsets and hashes
    romsongs.py build PRET OUT.o       assemble empty storage and relocation sites

PRET is a patched build copy after native-assets. The build and leak check
assemble mid2agb's source in a temporary directory. Only 'table' needs a ROM.
"""
import argparse
import hashlib
import os
from pathlib import Path
import re
import struct
import subprocess
import sys
import tempfile
from typing import NamedTuple

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/asm"))
from asm_filter import filter_program  # noqa: E402

TABLE = ROOT / "platform/dist/rom_songs.tsv"
GBA = 0x08000000
SONG_TABLE = 0x6b49f0  # gSongTable in the pinned USA ROM, eight bytes per entry
WORD = re.compile(r"^[ \t]*\.4byte[ \t]+(\w+)[ \t]*$", re.M)


class Song(NamedTuple):
    name: str
    group: str
    tracks: bytes  # native slot-relative commands, padded to four bytes
    header: bytes  # GBA layout, voicegroup zero, track pointers relative to start
    slots: tuple

    def gba_bytes(self, offset, voice):
        data = bytearray(self.tracks + self.header)
        h = len(self.tracks)
        struct.pack_into("<I", data, h + 4, GBA + voice)
        for pos in self.slots + tuple(range(h + 8, len(data), 4)):
            relative, = struct.unpack_from("<i", data, pos)
            target = relative + (pos if pos < h else 0)
            if not 0 <= target < h:
                raise ValueError(f"{self.name}: target outside tracks at {pos}")
            struct.pack_into("<I", data, pos, GBA + offset + target)
        return data


def filtered(path):
    with path.open() as f:
        return "".join(filter_program(f))


def assemble(pret):
    """One scratch object. Let GAS locate the words, including unaligned
    operands. Prefix each song with its lengths and list of slot offsets."""
    sound = Path(pret) / "sound"
    parts = [filtered(sound / "MPlayDef.s"), ".section .rodata\n"]
    songs = []
    for mid in sorted((sound / "songs/midi").glob("*.mid")):
        name = mid.stem
        source = filtered(mid.with_suffix(".s"))
        group = re.search(rf"\.equ\s+{name}_grp,\s*(\w+)", source)[1]
        source = re.sub(r'^\s*(?:\.include "MPlayDef.s"|\.end)\s*$', '', source, flags=re.M)
        body, header = source.split(f"\n{name}:")
        start = f".Lstart_{name}"
        slots = []

        def branch(match):
            slot = f".Lslot_{name}_{len(slots)}"
            slots.append(slot)
            return f"{slot}: .4byte {match[1]} - ."

        body = WORD.sub(branch, body)
        if WORD.findall(header)[:1] != [name + "_grp"]:
            raise ValueError(f"{name}: unexpected voicegroup")
        header = WORD.sub(lambda m: ".4byte 0" if m[1] == name + "_grp"
                          else f".4byte {m[1]} - {start}", header)
        parts.append(f".4byte {name} - {start}, .Lend_{name} - {start}\n")
        parts.extend(f".4byte {slot} - {start}\n" for slot in slots)
        parts.append(f"{start}:\n{body}\n{name}:{header}\n.Lend_{name}:\n")
        songs.append((name, group, len(slots)))

    with tempfile.TemporaryDirectory() as tmp:
        obj, raw = Path(tmp) / "songs.o", Path(tmp) / "songs.bin"
        subprocess.run([os.getenv("PRET_AS", "as"), "--fatal-warnings", "-o", obj],
                       input="".join(parts), text=True, check=True)
        subprocess.run([os.getenv("PRET_OBJCOPY", "objcopy"), "-O", "binary", "-j", ".rodata", obj, raw],
                       check=True)
        data = raw.read_bytes()
    pos = 0
    for name, group, count in songs:
        h, end = struct.unpack_from("<II", data, pos)
        slots = struct.unpack_from(f"<{count}I", data, pos + 8)
        pos += 8 + 4 * count
        header = data[pos + h:pos + end]
        if len(header) != 8 + 4 * header[0] or h > 65535 or any(s + 4 > h for s in slots):
            raise ValueError(f"{name}: unexpected song layout")
        yield Song(name, group, data[pos:pos + h], header, slots)
        pos += end
    if not songs or pos != len(data):
        raise ValueError("missing songs or unexpected assembly output")


def generate(pret, rom_path, out):
    rom = Path(rom_path).read_bytes()
    if hashlib.sha1(rom).hexdigest() != (ROOT / "third_party/pokeemerald/rom.sha1").read_text().split()[0]:
        raise ValueError("expected the USA ROM")
    names = re.findall(r"^\s*song (\w+),", (pret / "sound/song_table.inc").read_text(), re.M)
    headers = {name: struct.unpack_from("<I", rom, SONG_TABLE + 8*i)[0] - GBA
               for i, name in enumerate(names) if name != "dummy_song_header"}
    rows, groups = [], {}
    for song in assemble(pret):
        h = headers.pop(song.name)
        offset = h - len(song.tracks)
        voice = struct.unpack_from("<I", rom, h + 4)[0] - GBA
        data = song.gba_bytes(offset, voice)
        if groups.setdefault(song.group, voice) != voice or rom[offset:offset + len(data)] != data:
            raise ValueError(f"{song.name}: differs from ROM")
        rows.append(f"{song.name}\t{offset:#x}\t{len(data)}\t{song.group}\t{voice:#x}\t{hashlib.sha1(data).hexdigest()}\n")
    if headers or len(set(groups.values())) != len(groups):
        raise ValueError(f"missing songs or inconsistent voicegroups: {sorted(headers)}")
    out.write_text("# USA ROM, tools/dist/romsongs.py table. Offsets, sizes and hashes only.\n"
                   "# name\toffset\tsize\tvoicegroup\tvoice_offset\tsha1\n" + "".join(rows))
    print(f"{len(rows)} songs, {len(groups)} voicegroups -> {out}")


def checked_songs(pret):
    rows = [line.split() for line in TABLE.read_text().splitlines() if not line.startswith("#")]
    for song, row in zip(assemble(pret), rows, strict=True):
        name, start, size, group, voice, sha1 = row
        offset, voice = int(start, 0), int(voice, 0)
        data = song.gba_bytes(offset, voice)
        if (song.name, song.group, len(data), hashlib.sha1(data).hexdigest()) != (name, group, int(size), sha1):
            raise ValueError(f"{song.name}: stale {TABLE}")
        yield song, offset, voice, data


def build(pret, out):
    parts = []
    for song, offset, voice, _ in checked_songs(pret):
        # struct romsong_site in platform/rom_assets.c. The header follows
        # the tracks at the next eight-byte boundary (asm_filter.widen_song).
        name, size, count = song.name, len(song.tracks), song.header[0]
        parts.append(f"""
.bss
.balign 8
.Ltracks_{name}:
{f".skip {size}" if size else ""}
.balign 8
.global {name}
{name}:
.skip {16 + 8 * count}
.section .rodata
.balign 2
.Lslots_{name}:
""")
        if song.slots:
            parts.append(".2byte " + ",".join(map(str, song.slots)) + "\n")
        parts.append(f"""
.section romsong_sites,"aw",%progbits
.balign 8
.8byte .Ltracks_{name}, {song.group}, .Lslots_{name}
.4byte {offset}, {voice}
.2byte {size}, {len(song.slots)}, {count}, 0
""")
    subprocess.run([os.getenv("PRET_AS", "as"), "--noexecstack", "--fatal-warnings", "-o", out],
                   input="".join(parts), text=True, check=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=["table", "build"])
    parser.add_argument("pret", type=Path)
    parser.add_argument("path", type=Path)
    parser.add_argument("out", nargs="?", type=Path, default=TABLE)
    args = parser.parse_args()
    if args.mode == "table":
        generate(args.pret, args.path, args.out)
    else:
        build(args.pret, args.path)
