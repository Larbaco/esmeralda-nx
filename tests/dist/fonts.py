"""Fill all five Latin fonts from unpatched data, compare with patch 0110."""
import ctypes as c
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/dist"))
import romassets  # noqa: E402
import romfonts  # noqa: E402


def check(pret, tmp):
    assets = romassets.Assets(ROOT / "platform/dist/rom_assets.tsv", pret)
    source = subprocess.check_output(["cc", "-E", "-iquote", "include", "-DMODERN=1",
                                      "-DPLATFORM_NATIVE=1", "src/fonts.c"], cwd=pret, text=True)
    (tmp / "fonts.c").write_text(romassets.transform_c(source, assets))
    subprocess.run(["cc", "-shared", "-fPIC", "-O2", "-Wl,-z,defs", "-o", tmp / "fonts.so",
                    ROOT / "platform/rom_assets.c", tmp / "fonts.c"], check=True)
    image = bytearray(16 << 20)
    for path, (offset, size) in assets.checked.items():
        data = assets.widths.get(path) or romfonts.original_asset(path, (pret / path).read_bytes())
        image[offset:offset + size] = data
    lib = c.CDLL(str(tmp / "fonts.so"))
    copied = c.c_size_t()
    buf = (c.c_ubyte * len(image)).from_buffer(image)
    assert lib.rom_assets_fill(buf, len(image), c.byref(copied)) == len(assets.checked)
    checked = 0
    for match, _ in romfonts.widths(source):
        name = match[1]
        glyphs = name.removesuffix("Widths") + "s"
        path = next(p for p in assets.checked if romfonts.LATIN.fullmatch(p)
                    and p.split("latin_")[1].split(".")[0].replace("_", "") == name.removeprefix("gFont").removesuffix("LatinGlyphWidths").lower())
        for symbol, expected in [(glyphs, (pret / path).read_bytes()),
                                 (name, bytes(map(int, match[2].replace(",", " ").split())))]:
            assert bytes((c.c_ubyte * len(expected)).in_dll(lib, symbol)) == expected, symbol
        checked += 1
    assert checked == 5
    print("romfonts: all 5 Latin fonts and widths match patch 0110")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        check(Path(sys.argv[1]), Path(tmp))
