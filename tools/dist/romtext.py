#!/usr/bin/env python3
"""D3. Generate the offset index, or feed the same strings to D1 and CI.

    python3 -I tools/dist/romtext.py PRET ROM [OUT]

PRET is a patched build copy after native-assets. Only the table generator
needs a ROM. A digest identifies content, independent of host ABI, symbol
visibility, order, line numbers, duplicates and intervening port patches.
"""
import hashlib
import os
from pathlib import Path
import re
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from incbin import IncbinError, TOKEN_RE  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
TABLE = ROOT / "platform/dist/rom_text.tsv"
MARKER = re.compile(r'^# \d+ "([^"]+)"')
CALL = re.compile(r'\b_{1,2}\s*\(')
HEX = re.compile(r'0x([0-9a-fA-F]{2})')
# At this pin all the literals in these sources are the port's own
# settings / controls / quit / QoL UI. Headers included from them are separate.
OWN = re.compile(r'(?:^|/)(?:src/(?:option_menu|start_menu|port_qol|port_qol_w3b)\.c|platform/ptbr_\w+\.inc)$')


def decode(line):
    return bytes(int(v, 16) for v in HEX.findall(line))


def c_literals(text, pret):
    """Yield (start, end, encoded bytes). Batch with pret's actual encoder."""
    if not CALL.search(text):
        return
    calls = []
    own = False
    start = None
    for tok in TOKEN_RE.finditer(text):
        if tok.lastgroup == "pp":
            marker = MARKER.match(tok[0])
            if marker:
                own = bool(OWN.search(marker[1]))
        elif start is not None:
            if tok[0] == ")":
                calls.append((start, tok.end()))
                start = None
        elif not own and tok[0] in ("_", "__") and CALL.match(text, tok.start()):
            start = tok.start()
    if start is not None:
        raise IncbinError("unterminated text expression")
    if not calls:
        return
    batch = "\n".join(text[a:b].replace("\n", " ") for a, b in calls) + "\n"
    preproc = os.environ.get("PRET_PREPROC", "tools/preproc/preproc")
    encoded = subprocess.check_output([preproc, "-i", "romtext.c", "charmap.txt"],
                                      cwd=pret, input=batch, text=True).splitlines()
    if len(encoded) != len(calls):
        raise IncbinError("unexpected number of encoded strings")
    for (a, b), line in zip(calls, encoded):
        if not line.startswith("{ ") or not line.endswith(" }"):
            raise IncbinError("unexpected preproc string output")
        yield a, b, decode(line)


def asm_blocks(lines):
    """Coalesce consecutive .string lines without crossing a label."""
    block = bytearray()
    for line in lines:
        if line.lstrip().startswith(".romtext "):
            block.extend(decode(line))
            continue
        if block:
            yield bytes(block)
            block.clear()
        yield line
    if block:
        yield bytes(block)


def references(pret):
    """Independently preprocess the pin for generation and ROM-free CI."""
    for src in sorted(Path(pret, "src").glob("*.c")):
        path = "src/" + src.name
        cpp = subprocess.check_output(["cc", "-E", "-iquote", "include", "-DMODERN=1",
                                       "-DPLATFORM_NATIVE=1", "-Wno-trigraphs", path], cwd=pret, text=True)
        for _, _, data in c_literals(cpp, pret):
            if data:
                yield path, data
    for src in sorted(Path(pret, "data").glob("*.s")):
        path = "data/" + src.name
        lines = subprocess.check_output([ROOT / "tools/asm/pretas", "text", pret, path], text=True)
        for data in asm_blocks(lines.splitlines()):
            if isinstance(data, bytes):
                yield path, data


def digest(data):
    return hashlib.sha1(data).hexdigest()


def table(pret, rom_path, output):
    rom = Path(rom_path).read_bytes()
    if digest(rom) != (ROOT / "third_party/pokeemerald/rom.sha1").read_text().split()[0]:
        raise SystemExit("romtext: expected the USA ROM")
    rows = {}
    count = size = missing = 0
    for path, data in references(pret):
        count += 1
        size += len(data)
        key = digest(data)
        if key in rows:
            continue
        pos = rom.find(data)
        if pos < 0:
            print(f"romtext: {path}: not in ROM: {key} ({len(data)} bytes)", file=sys.stderr)
            missing += 1
        rows[key] = (pos, len(data))
    if missing:
        raise SystemExit(f"romtext: {missing} missing strings")
    with Path(output).open("w") as f:
        f.write(f"# USA ROM {digest(rom)}. tools/dist/romtext.py\n# sha1\trom_offset\tsize\n")
        for key, (pos, length) in sorted(rows.items()):
            f.write(f"{key}\t{pos:#08x}\t{length}\n")
    print(f"romtext: {count} sites, {size} bytes, {len(rows)} distinct strings")


class TextIndex:
    """Lazy per compiler invocation. Only units with text read the index."""

    def __init__(self):
        self.rows = None

    def entry(self, data):
        if self.rows is None:
            self.rows = {}
            for line in TABLE.read_text().splitlines():
                if line.startswith("#"):
                    continue
                key, offset, size = line.split("\t")
                self.rows[key] = (int(offset, 0), int(size))
        key = digest(data)
        if key not in self.rows or self.rows[key][1] != len(data):
            raise IncbinError(f"unlisted text {key} ({len(data)} bytes), regenerate {TABLE}")
        return self.rows[key]


if __name__ == "__main__":
    if len(sys.argv) not in (3, 4):
        raise SystemExit(__doc__)
    table(sys.argv[1], sys.argv[2], sys.argv[3] if len(sys.argv) == 4 else TABLE)
