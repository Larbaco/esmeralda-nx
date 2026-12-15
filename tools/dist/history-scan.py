#!/usr/bin/env python3
"""Scan every blob in the git history for game content (docs/DISTRIBUTION.md, D5).

    history-scan.py --rom ROM [--repo DIR] [--refs REVS...] [--pret-tree PRET] [--json OUT]
    history-scan.py --rom ROM --self-test

Read-only. It walks every blob reachable from REVS (default: --all, so every
branch, tag and stash) and reports:

  shape     names like a ROM, BIOS or save (*.gba, *.bin, *.sav, *.srm, *.rtc,
            *.sa1, *.fla, gba_bios*), a size a GBA image has (16 or 32 MiB, 128,
            64 or 16 KiB), a GBA cartridge header (the Nintendo logo at 0x04),
            the GBA flash save's sector signature, or the ROM's own SHA-1.
  rom       every blob with a run of 64 or more bytes equal to the ROM, found
            with leak-check.py's anchor index (its informative-block filter
            and run finder, so the counts mean the same as the NRO's).
  pret      every blob that is byte-identical to a file of the pinned pret
            tree (git ls-tree of PRET, default third_party/pokeemerald), and
            every path that looks like a pret asset outside that submodule
            (graphics/, sound/, *.png in such paths, *.pcm, *.latfont, ...).

The ROM is only read, from the path given; nothing is written next to it.
Exit status 1 when any shape, rom or pret finding is left.
"""

import argparse
import hashlib
import importlib.util
import json
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))

spec = importlib.util.spec_from_file_location("leakcheck", os.path.join(HERE, "leak-check.py"))
leakcheck = importlib.util.module_from_spec(spec)
spec.loader.exec_module(leakcheck)

ROM_NAMES = re.compile(r"(\.(gba|bin|sav|srm|rtc|sa1|fla|agb|mb)$)|(^|/)gba_bios", re.I)
ROM_SIZES = {16 << 20: "16 MiB (ROM)", 32 << 20: "32 MiB (ROM)", 128 << 10: "128 KiB (flash save)",
             64 << 10: "64 KiB (flash save)", 16 << 10: "16 KiB (BIOS size)"}
NINTENDO_LOGO = bytes.fromhex("24ffae51699aa2213d84820a84e409ad")
FLASH_SIGNATURE = (0x08012025).to_bytes(4, "little")
PRET_ASSET_PATH = re.compile(
    r"(^|/)(graphics|sound)/|\.(pcm|latfont|hwjpnfont|fwjpnfont|1bpp|2bpp|4bpp|8bpp|gbapal|lz|rl|smol|aif|mid)$", re.I)


REPO = ROOT


def git(*args, inp=None):
    return subprocess.run(["git", "-C", REPO, *args], input=inp, capture_output=True, check=True).stdout


def blobs(revs):
    """{sha: first path seen} of every blob reachable from revs."""
    listing = git("rev-list", "--objects", *revs).decode("utf-8", "surrogateescape")
    paths = {}
    for line in listing.splitlines():
        sha, _, path = line.partition(" ")
        paths.setdefault(sha, path)
    check = git("cat-file", "--batch-check=%(objectname) %(objecttype) %(objectsize)",
                inp="\n".join(paths).encode()).decode()
    out = {}
    for line in check.splitlines():
        sha, kind, size = line.split()
        if kind == "blob":
            out[sha] = (paths[sha], int(size))
    return out


def read_blobs(shas):
    """Yield (sha, bytes) for shas, in order, with one cat-file --batch."""
    proc = subprocess.Popen(["git", "-C", REPO, "cat-file", "--batch"], stdin=subprocess.PIPE,
                            stdout=subprocess.PIPE)
    for sha in shas:
        proc.stdin.write(sha.encode() + b"\n")
        proc.stdin.flush()
        header = proc.stdout.readline().split()
        size = int(header[2])
        data = proc.stdout.read(size)
        proc.stdout.read(1)
        yield sha, data
    proc.stdin.close()
    proc.wait()


def all_paths(sha, revs):
    """[(commit, path)] where a blob appears: the commits that add or change it."""
    out = git("log", *revs, "--format=commit %h", "--name-only", f"--find-object={sha}", "--no-renames")
    rows, commit = [], None
    for line in out.decode("utf-8", "surrogateescape").splitlines():
        if line.startswith("commit "):
            commit = line[7:]
        elif line:
            rows.append((commit, line))
    return rows


def pret_tree(pret):
    out = subprocess.run(["git", "-C", pret, "ls-tree", "-r", "HEAD"], capture_output=True, check=True).stdout
    tree = {}
    for line in out.decode().splitlines():
        meta, path = line.split("\t", 1)
        _, kind, sha = meta.split()
        if kind == "blob":
            tree.setdefault(sha, path)
    return tree


def self_test(rom_path, pret):
    """Plant one finding of each kind in a scratch repo (a ROM slice in a
    renamed file, a save-shaped file, a copied pret PNG) and in a deleted
    commit on a side branch, then check the scan reports every one."""
    import tempfile
    with open(rom_path, "rb") as f:
        rom = f.read()
    sha, path = next((s, p) for s, p in pret_tree(pret).items() if p.endswith(".png"))
    with tempfile.TemporaryDirectory() as tmp:
        def run(*a):
            subprocess.run(["git", "-C", tmp, *a], check=True, capture_output=True)
        run("init", "-q", "-b", "main")
        run("config", "user.email", "test@example.invalid")
        run("config", "user.name", "test")
        with open(os.path.join(tmp, "notes.txt"), "wb") as f:
            f.write(b"plain text\n" + rom[0x100000:0x100000 + 200] + b"\n")
        with open(os.path.join(tmp, "copied.png"), "wb") as f:
            f.write(subprocess.run(["git", "-C", pret, "cat-file", "blob", sha], capture_output=True,
                                   check=True).stdout)
        run("add", ".")
        run("commit", "-q", "-m", "plant")
        run("checkout", "-q", "-b", "side")
        save = bytearray(128 << 10)
        save[0xFF8:0xFFC] = FLASH_SIGNATURE
        with open(os.path.join(tmp, "x.sav"), "wb") as f:
            f.write(save)
        run("add", ".")
        run("commit", "-q", "-m", "save")
        run("rm", "-q", "x.sav")
        run("commit", "-q", "-m", "drop save")
        run("checkout", "-q", "main")
        out = os.path.join(tmp, "out.json")
        status = main(["--rom", rom_path, "--repo", tmp, "--pret-tree", pret, "--json", out])
        with open(out) as f:
            got = json.load(f)
    want = {"rom": {"notes.txt"}, "pret": {"copied.png"}, "shape": {"x.sav"}}
    ok = status == 1 and all({r["path"] for r in got[k]} == v for k, v in want.items())
    ok = ok and got["rom"][0]["bytes"] == 200 and set(got["shape"][0]["why"]) >= {"name", "flash save signature"}
    print("self-test", "passed" if ok else "FAILED")
    return 0 if ok else 1


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--rom", required=True)
    ap.add_argument("--refs", nargs="*", default=["--all"])
    ap.add_argument("--pret-tree", default=os.path.join(ROOT, "third_party", "pokeemerald"))
    ap.add_argument("--json")
    ap.add_argument("--repo", default=ROOT)
    ap.add_argument("--self-test", action="store_true")
    args = ap.parse_args(argv)
    if args.self_test:
        return self_test(args.rom, args.pret_tree)
    global REPO
    REPO = args.repo

    with open(args.rom, "rb") as f:
        rom = f.read()
    rom_sha1 = hashlib.sha1(rom).hexdigest()
    refs = [("rom", rom, True)]
    index = leakcheck.build_index(refs)

    found = blobs(args.refs)
    pret = pret_tree(args.pret_tree)
    empty = "e69de29bb2d1d6434b8b29ae775ad8c2e48c5391"
    shape, rom_hits, pret_hits = [], [], []
    for sha, data in read_blobs(sorted(found)):
        path, size = found[sha]
        reasons = []
        if ROM_NAMES.search(path):
            reasons.append("name")
        if size in ROM_SIZES:
            reasons.append(ROM_SIZES[size])
        if data[4:20] == NINTENDO_LOGO:
            reasons.append("GBA header")
        if size >= 0x1000 and data[0xFF8:0xFFC] == FLASH_SIGNATURE:
            reasons.append("flash save signature")
        if hashlib.sha1(data).hexdigest() == rom_sha1:
            reasons.append("the ROM itself")
        if reasons:
            shape.append({"blob": sha, "path": path, "size": size, "why": reasons})
        if size >= leakcheck.MIN_RUN:
            runs = leakcheck.find_runs(data, refs, index)
            if runs:
                rom_hits.append({"blob": sha, "path": path, "size": size,
                                 "bytes": sum(e - s for s, e, _, _ in runs),
                                 "longest": max(e - s for s, e, _, _ in runs),
                                 "runs": [(s, e - s, ro) for s, e, _, ro in runs[:20]]})
        if sha in pret and sha != empty:
            pret_hits.append({"blob": sha, "path": path, "size": size, "pret": pret[sha], "why": "identical"})
        elif PRET_ASSET_PATH.search(path) and not path.startswith("third_party/pokeemerald/"):
            pret_hits.append({"blob": sha, "path": path, "size": size, "pret": None, "why": "asset-like path"})

    for row in shape + rom_hits + pret_hits:
        row["where"] = all_paths(row["blob"], args.refs)

    print(f"blobs scanned: {len(found)}, {sum(s for _, s in found.values())} bytes, refs {' '.join(args.refs)}")
    print(f"ROM sha1 {rom_sha1}")
    print(f"\n## shape ({len(shape)})")
    for r in shape:
        print(f"{r['blob'][:10]} {r['size']:>9} {', '.join(r['why'])}: {r['path']}")
        for c, p in r["where"]:
            print(f"    {c} {p}")
    print(f"\n## ROM-equal runs of 64+ bytes ({len(rom_hits)})")
    for r in rom_hits:
        print(f"{r['blob'][:10]} {r['size']:>9} {r['bytes']} bytes, longest {r['longest']}: {r['path']}")
        for s, n, ro in r["runs"]:
            print(f"    blob+{s:#x} {n} bytes = ROM+{ro:#x}")
        for c, p in r["where"]:
            print(f"    {c} {p}")
    print(f"\n## pret files ({len(pret_hits)})")
    for r in pret_hits:
        print(f"{r['blob'][:10]} {r['size']:>9} {r['why']}{' = ' + r['pret'] if r['pret'] else ''}: {r['path']}")
        for c, p in r["where"]:
            print(f"    {c} {p}")
    if args.json:
        with open(args.json, "w") as f:
            json.dump({"shape": shape, "rom": rom_hits, "pret": pret_hits}, f, indent=1)
    return 1 if shape or rom_hits or pret_hits else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
