"""Exercise every song relocation on the host without a ROM or game build.

    python3 -I tests/dist/songs.py build/nx-game/pret
"""
import ctypes as c
from pathlib import Path
import runpy
import struct
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/dist"))
import romsongs  # noqa: E402


def check(pret, tmp):
    songs = list(romsongs.checked_songs(pret))
    # Only song ranges in memory. Each voicegroup gets a distinct native
    # address to test the mapping independently of the real sample banks.
    image = bytearray(max(start + len(data) for _, start, _, data in songs))
    for _, start, _, data in songs:
        image[start:start + len(data)] = data
    voices = sorted({song.group for song, *_ in songs})
    (tmp / "voices.c").write_text("".join(f"char {name};\n" for name in voices))
    romsongs.build(pret, tmp / "songs.o")
    subprocess.run(["cc", "-shared", "-fPIC", "-O2", "-Wl,-z,defs", "-o", tmp / "songs.so",
                    ROOT / "platform/rom_assets.c", tmp / "voices.c", tmp / "songs.o"], check=True)
    lib = c.CDLL(str(tmp / "songs.so"))
    fill = lib.rom_assets_fill
    fill.argtypes = [c.c_void_p, c.c_size_t, c.POINTER(c.c_size_t)]
    copied = c.c_size_t()
    buf = (c.c_ubyte * len(image)).from_buffer(image)
    assert fill(buf, len(image) - 1, c.byref(copied)) == -1
    song, start, _, data = next(row for row in songs if row[0].slots)
    slot = song.slots[0]
    image[start + slot:start + slot + 4] = bytes(4)
    assert fill(buf, len(image), c.byref(copied)) == -1
    image[start:start + len(data)] = data
    assert fill(buf, len(image), c.byref(copied)) == len(songs)
    assert copied.value == sum(len(data) for _, _, _, data in songs)

    def address(name):
        return c.addressof(c.c_byte.in_dll(lib, name))

    for song, *_ in songs:
        header = address(song.name)
        base = header - ((len(song.tracks) + 7) & ~7)
        assert header % 8 == 0 and c.string_at(header, 4) == song.header[:4], song.name
        assert c.string_at(base, len(song.tracks)) == song.tracks, song.name
        assert c.c_void_p.from_address(header + 8).value == address(song.group), song.name
        for i in range(song.header[0]):
            offset, = struct.unpack_from("<I", song.header, 8 + 4 * i)
            assert c.c_void_p.from_address(header + 16 + 8 * i).value == base + offset, song.name
    # CI normally scans a clean NRO. Exercise both pointer encodings
    # and a complete effect shorter than the checker's normal window.
    leak = runpy.run_path(str(ROOT / "tools/dist/leak-check.py"))
    short = next(s.tracks for s, *_ in songs if 0 < len(s.tracks) < leak["MIN_RUN"])
    branch, _, _, raw = next(row for row in songs if row[0].slots)
    samples = [short, branch.tracks, bytes(raw)]
    chunks = [(0, data, "test") for data in samples + [bytes(128)]]
    assert leak["song_leaks"](pret, chunks) == sum(map(len, samples))
    print(f"romsongs: {len(songs)} songs, {len(voices)} voicegroups, {copied.value} bytes verified")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        check(Path(sys.argv[1]), Path(tmp))
