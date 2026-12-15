# Releases

The workflow is `.github/workflows/release.yml`, modelled on dw3-switch's
`switch-release.yml`. `tools/dist/release.py` holds the tag rules and packs
the files. The first public release, `v0.1.0-preview.1`, was published on
2026-12-15 (below).

## Tags

| Tag | GitHub | hbmenu shows (15 characters at most) |
|---|---|---|
| `v0.1.0-preview.N` | prerelease, not latest | `0.1.0-preview.N` (`0.1.0-p.N` from N = 10) |
| `v1.0.0-rc.N` | prerelease, not latest | `1.0.0-rc.N` |
| `v0.1.0`, `v1.0.0` | release, marked latest | `0.1.0`, `1.0.0` |

The workflow rejects any other shape. It also rejects a tag on a commit that
is not on `main`, and a tag whose release already exists. The version comes
from the tag (`NX_APP_VERSION`, `tools/build-nx.sh`). A local build shows
`0.1.0`.

## What a release holds

Three files, and nothing else:

| File | Contents |
|---|---|
| `esmeralda-nx-TAG.zip` | the SD folder: `switch/esmeralda-nx/esmeraldanx.nro` and `README.txt` (`tools/nx-sd-folder.sh`) |
| `esmeralda-nx-TAG-elf.zip` | `esmeralda-nx.elf` (unstripped, for `tools/symbolize-crash.sh`) and `BUILD_ID.txt` (tag, commit, GNU build ID, NRO SHA-1) |
| `README.txt` | the release notes, which are also the release body |

Before it publishes, the job runs the same checks as `nx.yml`:

1. the `romassets.py`, `romtables.py` and `release.py` self-tests;
2. the songs and fonts checks;
3. the ROM-free leak check, with all five flags.

Packing fails when any of these holds:

- a file looks like a ROM, BIOS or save, in `dist/` or inside a zip;
- the NRO's build ID is not the ELF's;
- the hbmenu version is not the tag's.

The game files never enter the build: the NRO reads them from the player's
ROM (`docs/DISTRIBUTION.md`).

## Notes

The template is `platform/switch/release/NOTES.md`. It is in English, then
Portuguese, then the own-ROM and not-affiliated lines in both languages.
`@TAG@`, `@NRO_SHA1@` and `@COMMIT@` are filled in when the files are
packed. Packing fails on any other placeholder. Before each tag, edit
Highlights and Known issues in both languages, and commit the change to
`main`.

## Publishing

```sh
git fetch origin
git tag -a v0.1.0-preview.1 -m "First public preview" origin/main
git push origin v0.1.0-preview.1     # starts release.yml
```

Actions → release → Run workflow, with a tag and **publish** unticked,
is a dry run. It runs the same build and checks and keeps the three files
as a 7-day artifact. Ticked, it publishes as a tag push does, and creates
the tag at the chosen commit.

Locally, after `NX_APP_VERSION=0.1.0-preview.1 tools/build-nx.sh`:
`python3 -I tools/dist/release.py pack v0.1.0-preview.1 dist`.

## The D5 dry run (2026-12-15)

Run 49472167900 (Actions → release, tag `v0.1.0-preview.1`, publish unticked,
on `9977417`, a pre-rewrite SHA: see `docs/evidence/d5/commit-map.txt`)
passed every step and skipped the publishing step. Its three
files hold only the NRO and README in the SD zip, and the ELF and
`BUILD_ID.txt` in the ELF zip. The NRO is SHA-1
`d4034b5dbec206e4661bf638f65cba9835947dfd`, with build ID `04158a56…` (equal
to the ELF's) and hbmenu version `0.1.0-preview.1`. Its CI leak check found
0 bytes. Locally, `leak-check.py --rom --fail-on-rom` on the same NRO found
0 unbudgeted bytes. No tag and no release were created. The run and its
artifact were deleted on 2026-12-15 with the other pre-rewrite runs, whose
metadata held the old email address.

## v0.1.0-preview.1 (2026-12-15)

https://github.com/Larbaco/esmeralda-nx/releases/tag/v0.1.0-preview.1, a
prerelease, published by run 49539642225 (tag push) on `8c64457`. Its three
files: `esmeralda-nx-v0.1.0-preview.1.zip` (`switch/esmeralda-nx/README.txt`
and `switch/esmeralda-nx/esmeraldanx.nro`), `esmeralda-nx-v0.1.0-preview.1-elf.zip`
(`esmeralda-nx.elf`, `BUILD_ID.txt`) and `README.txt`, the release body. No
`.gba`, `.bin` or `.sav`. The NRO is SHA-1
`9e4a133d69ae824178603296f16a05a2b1f77a19`, build ID `614cbf34…`. On the
NRO downloaded from the release, `leak-check.py` with the five fail flags
found 0 bytes in every category (`--tables` pointed at a local build of the
same commit, since the ELF zip has no build tree), and
`--rom --fail-on-rom` found 192 bytes, all budgeted, 0 not budgeted.
