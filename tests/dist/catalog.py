"""Compare every linked pair, with English compiled in and ROM-loaded.

    ESMERALDA_ROM=... python3 -I tests/dist/catalog.py build/dev build/dev-rom
"""
import hashlib
import os
from pathlib import Path
import shlex
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def probe(build, rom, output, mode):
    cache = (build / "CMakeCache.txt").read_text().splitlines()
    assert f"ESMERALDA_ASSETS_FROM_ROM:BOOL={mode}" in cache
    pret = Path(next(s.split("=", 1)[1] for s in cache if s.startswith("PRET_DIR:PATH=")))
    # Use the exact object list, libraries and flags from the host build.
    link = subprocess.check_output(["ninja", "-t", "commands", "esmeralda"], cwd=build, text=True)
    args = shlex.split(link.splitlines()[-1].split("&&")[1])
    args[args.index("-o")+1] = str(output)
    args += ["-Wl,--wrap=main", "-I", str(ROOT / "platform"), "-iquote", str(pret / "include"),
             str(ROOT / "tests/dist/catalog.c")]
    subprocess.run(args, check=True, cwd=build)
    return subprocess.check_output([output], input=rom)


if __name__ == "__main__":
    rom = Path(os.environ["ESMERALDA_ROM"]).read_bytes()
    assert hashlib.sha1(rom).hexdigest() == (ROOT / "third_party/pokeemerald/rom.sha1").read_text().split()[0]
    with tempfile.TemporaryDirectory() as tmp:
        ref = probe(Path(sys.argv[1]), rom, Path(tmp) / "compiled", "OFF")
        actual = probe(Path(sys.argv[2]), rom, Path(tmp) / "from-rom", "ON")
        assert actual == ref
        print("catalog: identical EN and PT-BR bytes, SHA-256", hashlib.sha256(actual).hexdigest())
