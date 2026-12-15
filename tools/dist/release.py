#!/usr/bin/env python3
"""The release's tag rules and files (docs/RELEASES.md, D5).

    release.py tag TAG          print the GitHub env lines for TAG, or exit 1
    release.py pack TAG OUT     pack the built NRO and ELF into OUT, or exit 1
    release.py --self-test

Tags are vX.Y.Z, vX.Y.Z-preview.N or vX.Y.Z-rc.N. A -preview or -rc tag is a
GitHub prerelease and never "latest". hbmenu shows the version without the
v, at most 15 characters (vX.Y.Z-preview.N becomes X.Y.Z-p.N when longer).

pack reads build/nx-game/esmeraldanx.nro and build/nx-game/cmake/esmeralda.elf
(tools/build-nx.sh) and writes exactly three files:

  esmeralda-nx-TAG.zip      the SD folder: switch/esmeralda-nx/esmeraldanx.nro
                            and README.txt (tools/nx-sd-folder.sh)
  esmeralda-nx-TAG-elf.zip  esmeralda-nx.elf and BUILD_ID.txt, to symbolize a
                            crash.txt from this NRO
  README.txt                the release notes (platform/switch/release/NOTES.md)

It refuses a ROM, BIOS or save anywhere in OUT or in a zip, an NRO whose build
id is not the ELF's, and an NRO whose hbmenu version is not the tag's.
"""

import hashlib
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
NRO = os.path.join(ROOT, "build", "nx-game", "esmeraldanx.nro")
ELF = os.path.join(ROOT, "build", "nx-game", "cmake", "esmeralda.elf")
NOTES = os.path.join(ROOT, "platform", "switch", "release", "NOTES.md")
TAG = re.compile(r"v(\d+)\.(\d+)\.(\d+)(?:-(preview|rc)\.([1-9]\d*))?")
GAME_FILE = re.compile(r"\.(gba|agb|bin|sav|srm|rtc|sa1|fla)$|(^|/)gba_bios", re.I)
NACP_VERSION = slice(0x3060, 0x3070)


class ReleaseError(Exception):
    pass


def parse_tag(tag):
    m = TAG.fullmatch(tag)
    if not m:
        raise ReleaseError(f"{tag!r} is not vX.Y.Z, vX.Y.Z-preview.N or vX.Y.Z-rc.N")
    version = tag[1:]
    if len(version) > 15:
        version = f"{m[1]}.{m[2]}.{m[3]}-{'p' if m[4] == 'preview' else 'rc'}.{m[5]}"
    if len(version) > 15:
        raise ReleaseError(f"{tag}: hbmenu shows 15 characters at most ({version})")
    pre = m[4] is not None
    return {
        "RELEASE_TAG": tag,
        "NX_APP_VERSION": version,
        "RELEASE_PRERELEASE": "true" if pre else "false",
        "RELEASE_LATEST": "false" if pre else "true",
        "RELEASE_TITLE": f"Pokémon Emerald NX {tag}",
    }


def nro_facts(data):
    """(build id hex, NACP display version) of an NRO image."""
    if data[0x10:0x14] != b"NRO0":
        raise ReleaseError("not an NRO (no NRO0 magic)")
    size = struct.unpack_from("<I", data, 0x18)[0]
    build_id = data[0x40:0x60].rstrip(b"\0").hex()
    if data[size:size + 4] != b"ASET":
        raise ReleaseError("the NRO has no asset section (icon and NACP)")
    nacp_offset, nacp_size = struct.unpack_from("<QQ", data, size + 0x18)
    nacp = data[size + nacp_offset:size + nacp_offset + nacp_size]
    if len(nacp) != 0x4000:
        raise ReleaseError(f"NACP is {len(nacp)} bytes, not 16 KiB")
    return build_id, nacp[NACP_VERSION].split(b"\0", 1)[0].decode()


def elf_build_id(path):
    out = subprocess.run(["readelf", "-n", path], capture_output=True, text=True, check=True).stdout
    m = re.search(r"Build ID: ([0-9a-f]+)", out)
    if not m:
        raise ReleaseError(f"{path} has no GNU build id")
    return m[1]


def refuse_game_files(out):
    for directory, _, names in os.walk(out):
        for n in names:
            path = os.path.join(directory, n)
            if GAME_FILE.search(n):
                raise ReleaseError(f"{path}: looks like a ROM, BIOS or save; refusing")
            if n.endswith(".zip"):
                with zipfile.ZipFile(path) as z:
                    for member in z.namelist():
                        if GAME_FILE.search(member):
                            raise ReleaseError(f"{path}: {member} looks like a ROM, BIOS or save; refusing")


def write_zip(path, files):
    """files: [(name in the zip, source path)], stored with a fixed date."""
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for name, src in files:
            info = zipfile.ZipInfo(name, date_time=(2026, 1, 1, 0, 0, 0))
            info.external_attr = 0o644 << 16
            info.compress_type = zipfile.ZIP_DEFLATED
            with open(src, "rb") as f:
                z.writestr(info, f.read())


def render_notes(template, tag, nro_sha1, commit):
    text = template.replace("@TAG@", tag).replace("@NRO_SHA1@", nro_sha1).replace("@COMMIT@", commit)
    left = re.findall(r"@[A-Z_]+@", text)
    if left:
        raise ReleaseError(f"notes template has unknown placeholders {sorted(set(left))}")
    return text


def pack(tag, out, nro=NRO, elf=ELF, notes=NOTES):
    facts = parse_tag(tag)
    for path in (nro, elf, notes):
        if not os.path.isfile(path):
            raise ReleaseError(f"missing {path}")
    with open(nro, "rb") as f:
        data = f.read()
    build_id, version = nro_facts(data)
    if build_id != elf_build_id(elf):
        raise ReleaseError(f"the NRO's build id {build_id} is not the ELF's")
    if version != facts["NX_APP_VERSION"]:
        raise ReleaseError(f"the NRO shows version {version!r} in hbmenu, the tag wants "
                           f"{facts['NX_APP_VERSION']!r} (build with NX_APP_VERSION set)")
    nro_sha1 = hashlib.sha1(data).hexdigest()
    commit = subprocess.run(["git", "-C", ROOT, "rev-parse", "HEAD"], capture_output=True, text=True,
                            check=True).stdout.strip()

    if os.path.exists(out):
        shutil.rmtree(out)
    os.makedirs(out)
    with tempfile.TemporaryDirectory() as sd:
        subprocess.run([os.path.join(ROOT, "tools", "nx-sd-folder.sh"), sd], check=True,
                       stdout=subprocess.DEVNULL)
        folder = os.path.join(sd, "switch", "esmeralda-nx")
        got = sorted(os.listdir(folder))
        if got != ["README.txt", "esmeraldanx.nro"]:
            raise ReleaseError(f"the SD folder holds {got}, not the NRO and README.txt")
        with open(os.path.join(folder, "esmeraldanx.nro"), "rb") as f:
            if hashlib.sha1(f.read()).hexdigest() != nro_sha1:
                raise ReleaseError("the SD folder's NRO is not the built one")
        write_zip(os.path.join(out, f"esmeralda-nx-{tag}.zip"),
                  [(f"switch/esmeralda-nx/{n}", os.path.join(folder, n)) for n in got])
    with tempfile.TemporaryDirectory() as tmp:
        ids = os.path.join(tmp, "BUILD_ID.txt")
        with open(ids, "w") as f:
            f.write(f"tag {tag}\ncommit {commit}\nbuild-id {build_id}\nesmeraldanx.nro sha1 {nro_sha1}\n")
        write_zip(os.path.join(out, f"esmeralda-nx-{tag}-elf.zip"),
                  [("esmeralda-nx.elf", elf), ("BUILD_ID.txt", ids)])
    with open(notes, encoding="utf-8") as f:
        text = render_notes(f.read(), tag, nro_sha1, commit)
    with open(os.path.join(out, "README.txt"), "w", encoding="utf-8") as f:
        f.write(text)

    refuse_game_files(out)
    want = sorted(["README.txt", f"esmeralda-nx-{tag}.zip", f"esmeralda-nx-{tag}-elf.zip"])
    if sorted(os.listdir(out)) != want:
        raise ReleaseError(f"{out} holds {sorted(os.listdir(out))}, not {want}")
    for n in want:
        print(f"{os.path.getsize(os.path.join(out, n)):>10} {n}")
    print(f"NRO sha1 {nro_sha1}, build id {build_id}, hbmenu version {version}")


def self_test():
    ok = True

    def check(cond, what):
        nonlocal ok
        print(("ok    " if cond else "FAIL  ") + what)
        ok = ok and cond

    check(parse_tag("v0.1.0")["RELEASE_LATEST"] == "true", "v0.1.0 is a normal release, latest")
    t = parse_tag("v0.1.0-preview.1")
    check(t["RELEASE_PRERELEASE"] == "true" and t["NX_APP_VERSION"] == "0.1.0-preview.1",
          "v0.1.0-preview.1 is a prerelease shown as 0.1.0-preview.1")
    check(parse_tag("v0.1.0-preview.10")["NX_APP_VERSION"] == "0.1.0-p.10", "a long preview shortens to -p.N")
    check(parse_tag("v1.0.0-rc.2")["NX_APP_VERSION"] == "1.0.0-rc.2", "an rc keeps its name")
    for bad in ("0.1.0", "v0.1", "v0.1.0-beta.1", "v0.1.0-preview.0", "v0.1.0;rm", "v0.1.0-preview.1 ",
                "v100.100.100-preview.100"):
        try:
            parse_tag(bad)
            check(False, f"{bad!r} refused")
        except ReleaseError:
            check(True, f"{bad!r} refused")
    try:
        render_notes("@TAG@ @NOPE@", "v0.1.0", "x", "y")
        check(False, "an unknown placeholder refused")
    except ReleaseError:
        check(True, "an unknown placeholder refused")
    with tempfile.TemporaryDirectory() as tmp:
        os.makedirs(os.path.join(tmp, "a"))
        write_zip(os.path.join(tmp, "a", "x.zip"), [("switch/esmeralda-nx/rom.gba", __file__)])
        try:
            refuse_game_files(tmp)
            check(False, "a .gba inside a zip refused")
        except ReleaseError:
            check(True, "a .gba inside a zip refused")
        open(os.path.join(tmp, "emerald.sav"), "w").close()
        try:
            refuse_game_files(tmp)
            check(False, "a .sav refused")
        except ReleaseError:
            check(True, "a .sav refused")
    print("self-test", "passed" if ok else "FAILED")
    return 0 if ok else 1


def main(argv):
    try:
        if argv == ["--self-test"]:
            return self_test()
        if len(argv) == 2 and argv[0] == "tag":
            for k, v in parse_tag(argv[1]).items():
                print(f"{k}={v}")
            return 0
        if len(argv) == 3 and argv[0] == "pack":
            pack(argv[1], argv[2])
            return 0
    except ReleaseError as e:
        print(f"release.py: {e}", file=sys.stderr)
        return 1
    print(__doc__, file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
