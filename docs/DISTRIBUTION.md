# Distributing the NRO, the dw3-switch way

The owner decided on 2026-12-14 to distribute the NRO publicly, the way dw3-switch
does. The NRO carries the port's code, and the game's content comes from the
player's own ROM when the game runs. dw3 ships its decompiled code and reads every
game file from the player's disc image; its release note says "No game files are
included: bring your own disc. Unofficial fan project, not affiliated with ...".
This repository has been public since 2026-12-15 and `v0.1.0-preview.1` was the first
release (`docs/RELEASES.md`).

What stays in the NRO, knowingly: **the decompiled C itself**, including the structs
that hold native pointers (D4, option C, the owner's decision). The decompilation is
derived from Nintendo's code, as dw3's is. What the NRO must not carry is any byte of
the game's content that sits equal to the ROM: graphics, palettes, tilemaps, map blocks,
sound samples, songs, English text, Latin fonts and data tables. The icon is the
official box art by the owner's exception (CLAUDE.md rule 1).

## How it works

The game refuses to run without the USA ROM (sha1 `f3ae0881…`), and reads and hashes
all 16 MiB at every launch. pret builds that ROM byte for byte, so every asset sits at
a fixed, known offset in it. The NRO needs only a table of `(symbol, ROM offset, size,
sha1)`. At boot it copies each range from the verified ROM into the asset's array,
keeping the same name and size, so `sizeof` and every use stay as they are. The
offsets and hashes are facts about the ROM, not its content.

Rules for every phase:
- The private dev build (`build/dev`) may keep pret's assets compiled in, for speed and
  for the gates. The release build must not, and the leak checker enforces it. The host
  gates run on both builds: `build/dev` and the from-ROM `build/dev-rom`.
- Saves stay GBA-layout. Nothing about saves changes.
- An asset whose bytes are not found in the ROM fails the table generation, so a table
  is always complete, and a table row whose bytes no longer match fails the build, so a
  stale table cannot build.

| Phase | What | Table |
|---|---|---|
| D0 | the leak checker | |
| D1 | binary assets (`INCBIN`, `INCGFX`, `.incbin`) | `platform/dist/rom_assets.tsv` |
| D2 | m4a song sequences | `platform/dist/rom_songs.tsv` |
| D3 | English text and Latin fonts | `platform/dist/rom_text.tsv` (+ font rows in `rom_assets.tsv`) |
| D4 | data tables | `platform/dist/rom_tables.tsv`, budget `rom_residual.tsv` |
| D5 | the release | |

## D0: the leak checker

`tools/dist/leak-check.py TARGET --pret PRET` counts the bytes of an NRO (or an ELF's
allocated sections) that lie in a run of 64 or more bytes equal to a run of one of
pret's asset files: every file an INCBIN, INCGFX or `.incbin` names
(`tools/dist/incbin.py`) and the other binary assets in the build copy. It needs no
ROM, so CI runs it. `--rom ROM` compares with the whole ROM instead, so songs, text
and tables count too; a byte takes the category of the asset-table range it matches, or
else of the ELF symbol it is in (`--elf`; an NRO's offsets are its ELF's addresses).
Limits: a file shorter than 64 bytes (most palettes) is found only with `--rom`; anchor
blocks that ordinary tables hold too (under 4 distinct bytes, or counting sequences)
are not indexed; symbol categories are approximate; a struct with pointers is laid out
differently from the ROM natively, so the ROM-mode count is a lower bound for those.

The five flags the release runs, each failing the run on any byte of its category:
`--fail-on-incbin --fail-on-songs --fail-on-text --fail-on-fonts --fail-on-tables`.
The ROM-free check also compares the expected offset/length multiplicities with the
linked NRO's registry using its ELF layout (every destination must be empty, even a
single byte) and scans the byte level independently. A compiled-in host executable
fails them (CI would catch compiling the content in again).

```sh
python3 -I tools/dist/leak-check.py build/nx-game/esmeraldanx.nro \
  --pret build/nx-game/pret --elf build/nx-game/cmake/esmeralda.elf \
  --fail-on-incbin --fail-on-songs --fail-on-text --fail-on-fonts --fail-on-tables
```

`--rom ROM --fail-on-rom` (local, with the ROM) fails on any 64-byte run of the NRO
equal to the ROM, except the strings `platform/dist/rom_residual.tsv` lists by SHA-1 and
size with their reasons. Only this check can see a table that a pret bump adds, because
CI has no ROM.

## D1: INCBIN'd assets from the ROM

**How INCBIN became data.** In C, `tools/pretcc` runs pret's `tools/preproc` on the cpp
output as pret's Makefile does, which expands `INCBIN_U8/16/32("file", ...)` and
`INCGFX_U8/16/32("source", ".ext"[, "args"])` (the converted file
`build/assets/<source><args><ext>`) into initializer lists. In assembly,
`tools/asm/pretas data` runs preproc, which inlines every `.include` (so the generated
`data/layouts/layouts.inc` reaches `data/maps.s`), and the assembler reads each
`.incbin` itself; `asm_filter.py` moves `.rodata` to `.data.rel.ro`.

**The table.** `tools/dist/gen-rom-table.py PRET ROM` looks up every file an INCBIN,
INCGFX or `.incbin` names in the ROM and writes `platform/dist/rom_assets.tsv`: one line
per file with its path in the build copy, ROM offset, size and SHA-1, and no ROM bytes.
A file found more than once (a palette two screens share) is listed at its lowest
offset; a file not found fails the run. Rerun it after a pret bump or a patch that
changes an asset. Only wholly original files belong in `platform/dist/own_assets.txt`
(the build keeps these compiled in; it is empty now).

**The build option.** `-DESMERALDA_ASSETS_FROM_ROM=ON` (`cmake/dist.cmake`) gives
`pretcc` and `pretas` the table, and `tools/dist/romassets.py` rewrites each site before
it is compiled:

- **C.** `static const u16 sFoo[] = INCBIN_U16("x");` becomes non-const storage
  `sFoo__rom` with a zero initializer of the same shape (`{[N-1] = 0}`, so `[]` keeps its
  size), in `.bss.romasset`, plus `extern const u16 sFoo[sizeof(sFoo__rom) /
  sizeof(sFoo__rom[0])];` and `.set sFoo, sFoo__rom` in asm. The compiler sees `sFoo` as
  an extern with no initializer, so it cannot fold a read of it to zero (which it does
  through an `alias` attribute or a const definition). `sizeof`, `const` uses and the
  `ALIGNED(n)` that pret's copy macros check with `_Alignof` stay as they were. A static's
  alias is a local symbol, so its extern is `visibility("hidden")`: through the GOT the
  assembler names a local symbol by its section plus an addend and AArch64 ld resolves
  that to the section's start (the first NRO run read the wrong object). An INC inside a
  larger initializer (rows of `sTextWindowPalettes[][16]`, struct members, `[MAPPOPUP_THEME_WOOD] = ...`)
  is located by its designator path and the rest stays in `.data.romasset`. A positional
  INC beside a scalar is refused, because brace elision would move it.
- **Assembly.** `.incbin "x"` becomes `.space N` under a local label, and a file that has
  one moves its read-only sections to `.data`.
- **Registry.** Each file of each site adds `{dst, rom_offset, size}` to the section
  `romasset_sites`. `platform/main.c` keeps the ROM image the gate read and hashed;
  `rom_assets_fill` (`platform/rom_assets.c`) copies every entry from it, and then the
  image is freed (so only one ROM image is held at a time, and no thread can read the ROM
  later).
- **Checks.** Each file's size and SHA-1 in the build copy must equal the table's, or the
  build fails. `romassets.py --self-test` compiles each declaration shape, fills it and
  reads it back, and checks that `-fPIC` code reaches no static through the GOT.

The NRO is always a from-ROM build (the option defaults to ON for the Switch); the host
build defaults to OFF. The sound samples and map blocks are `.space` in `.data`, so they
still take file bytes, as zeros. The boot line is `esmeralda: ROM checked in N ms; M
assets (B bytes) copied from it in N ms`.

## D2: m4a songs from the ROM

`python3 -I tools/dist/romsongs.py table PRET ROM` (after `native-assets`) regenerates
`platform/dist/rom_songs.tsv`. It verifies the USA SHA-1 and follows the 8-byte entries
of `gSongTable` at ROM offset `0x6b49f0` in the order of `sound/song_table.inc`. The 530
used entries cover 210 music sequences (`mus_*`), 269 effects (`se_*`) and 51 phonemes
(`ph_*`); the 80 unused entries point to the same empty header. Each song's tracks
immediately precede its header, four-byte aligned. The table records the song and
voicegroup names, ROM offsets, total size and SHA-1.

The generator assembles mid2agb's sources in one temporary object (GAS evaluates the
labels and records the position of every track `.word`), reconstructs the GBA pointers
and compares **every byte** of each song with the verified ROM, padding and header
included. A from-ROM build repeats the assembly and checks every row against the
reconstructed bytes and SHA-1 without the ROM. It links only zeroed storage in `.bss`,
the operand offsets and one 40-byte `romsong_sites` record per song.

**Relocation at boot.** `rom_assets_fill` reads the songs before freeing the image. Each
site describes the tracks, the linked voicegroup, the operand positions and the expected
ROM layout; the loader checks the source range, track count, voicegroup address, operand
bounds and target range.
- *Track commands* keep their layout. Each branch operand (8,380 of them) becomes a signed
  displacement for `ReadSlotPtr`: the GBA target minus the GBA address of the operand
  itself. Both move by the same amount, so backward jumps and pattern calls work at any
  load address. `memcpy` handles unaligned words.
- *Song headers:* the public song symbol is eight-byte aligned. Copy the four header bytes,
  leave four bytes of padding, store the native address of the matching voicegroup at byte
  8, and for each track pointer (2,082) subtract the song's GBA start from the ROM pointer
  and add the offset to the native track buffer. The eight-byte pointers start at byte 16.
  The m4a readers and the save layout are unchanged.

Checks: `python3 -I tests/dist/songs.py PRET` runs against an in-memory buffer of
reconstructed songs with stub voicegroups (all relocations, a truncated buffer, an invalid
jump). `--fail-on-songs` scans the native track streams and GBA song objects independently
of INCBIN files. Both host builds and the NRO give byte-identical WAVs for `--headless
--replay tests/route/first-gym.replay --audio-dump PATH`.

## D3: English text and Latin fonts from the ROM

After `native-assets`, regenerate the indexes with the verified USA ROM (only the indexes
of offsets, lengths and SHA-1 hashes go into git):

```sh
python3 -I tools/dist/romtext.py build/nx-game/pret "$ESMERALDA_ROM"
python3 -I tools/dist/gen-rom-table.py build/nx-game/pret "$ESMERALDA_ROM"
```

`romtext.py` finds the distinct byte strings of the ROM (15,642). Each occurrence gets its
own destination, even when two strings share a source offset. Each from-ROM compilation
looks up the encoded bytes by SHA-1 and checks their length against
`platform/dist/rom_text.tsv`; a missing string fails generation or compilation. D1's
bounds-checked boot copy runs before the settings and the first game code. The sites are
script strings and Braille (assembly) and C declarations and fields, including generated
map names.

- Patch 0170 gives pret's assembler preprocessor an opt-in `.romtext` directive for
  `.string` and `.braille`. The filter joins adjacent lines, stops at each label and emits
  the same amount of writable space, so script operands, alignment and labels keep their
  layout.
- For C the filter passes the expanded `_()` and `__()` expressions through pret's encoder
  in batches. D1's declaration rewrite supplies writable storage behind the original
  symbols, including the real strides of species, moves and struct members. Compile-time
  checks bound each copy. The fishing dot was an automatic array and now has static storage.
- **Source exclusions:** the port's own text, `OWN` in `romtext.py`: `option_menu.c`,
  `start_menu.c` and `port_qol*.c`, plus generated Portuguese literals. New text goes only
  there, and never as a literal equal to a ROM string (the check budgets Portuguese
  literals, including shared names and suffixes). Replay exports skip private backing
  objects and registry records.
- The address keys of patches 0150-0153 still point to the game's English symbols, so there
  is no persisted address to rekey. `python3 -I tests/dist/catalog.py build/dev
  build/dev-rom` (with `ESMERALDA_ROM`, on the two host builds) relinks each with a test
  entry point, compares every ROM-backed source with its copied range, and switches EN ->
  PT-BR -> EN at every catalog row; all rows must resolve with identical bytes in both.
- **Fonts.** The four blank cells go back to glyph zero's fill for hashing (`romfonts.py`).
  The five width arrays are entries named by symbol in `rom_assets.tsv`. Bit 31 of a site
  offset marks either kind of Latin object, and the loader masks it before checking bounds.
  It copies A/a/O/o, replaces only the rows where Ñ/ñ differ from N/n, and takes widths from
  the bases (patch 0110 adds the modified glyphs; no glyph bitmap is in the executable).
  `tests/dist/fonts.py` compares all 166,400 bytes after loading.
- `romtext.py` is the table generator for pret's `src/*.c` strings: web strings of the
  companion app are never seen by it (`docs/COMPANION.md`).

GDB sometimes selects the backing symbol, so the translation traces strip the `__rom`
suffix before looking up a key.

## D4: data tables from the ROM

**The owner's decision, 2026-12-15: option C, hybrid.**
- *Loaded from the ROM:* every byte the NRO still held equal to the ROM after D3: tables
  and script data (learnsets, experience curves, egg moves, point coordinates, Japanese
  glyph widths, script operands, instructions and movements), text-named symbols (trainer
  class and group IDs, context-menu window templates, hint types, flavor IDs and colors)
  and the edges of assets. They load at boot as D1-D3 do: an offset table with hashes,
  storage of the same size and name filled from the verified ROM, the original bytes gone.
- *Kept as code:* the large decompiled C structs that hold native pointers (species info,
  moves, items, trainers, ...). Their native layout differs from the ROM's, so they are not
  byte-equal to it, and they are compiled from the same decompilation, so they are code in
  the same sense.

**The table.** `tools/dist/romtables.py table OBJDIR ROM` reads the pret objects of a build
(`OBJDIR`: `build/nx-game/cmake`, the C objects and `data/*.o`) and writes
`platform/dist/rom_tables.tsv`: source, symbol or data label, byte offset in it, size, ROM
offset and SHA-1, no ROM bytes. A row covers no relocation (its bytes are the same at any
load address) and never covers bytes that a D1-D3 entry fills. Three kinds of range:
1. every relocation-free run of 64 or more bytes equal to the ROM (the leak check's anchors);
2. every whole data symbol of 16 or more informative bytes found in the ROM (small tables
   whose order differs from the ROM's);
3. every other copy, within the objects, of a row's bytes of 16 or more.

A Portuguese literal equal to an English string is left out (the port's own text). The
generator keeps the rows a loading build has zeroed, so a rerun on a D4 build adds only
what is new. **To regenerate from scratch** (a pret bump), leave only the table's three
header lines, build, then run the generator.

**The build.** With `ESMERALDA_ASSETS_FROM_ROM`, a C source that has rows is compiled to
assembly (`pretcc`), and data assembly takes the same path (`pretas`):
- `romtables.py asm` appends one D1 registry entry per row, naming the symbol plus the
  offset. In C only the labels the compiler emitted get an entry, and aliases defined with
  `.set` for an object it merged with an equal one (`-fipa-icf`) count as emitted (two
  zeroed tables once had no entry until the inventory check caught it).
- After the assembler runs, `romtables.py obj` checks each row against the object: one
  symbol of that name, the range inside a data section, no relocation in it, no other ROM
  copy over it, a registry entry with exactly that destination and ROM range, and the
  SHA-1. Any failure fails the build. Then it writes zeros over the bytes and renames each
  read-only section that holds a range to `.data.romtable_*`, so the boot copy may write
  it. Nothing in the object moves, so section anchors and relocations stay valid, and the
  compiler saw the real values, so any read it folded is still right.
- It writes the original bytes to `OBJ.romtables` in the build tree for the CI check (never
  distributed).
- `romtables.py --self-test` compiles a table, a struct with a pointer, a mutable array and
  an ICF alias, loads and reads them back, and refuses a stale row and a range over a pointer.

**The checks.** `--fail-on-tables` (no ROM, CI): the references are the original bytes of
every range (`OBJ.romtables` under `--tables DIR`, by default the ELF's directory), scanned
in 64-byte runs and as whole ranges of 16 or more informative bytes; with `--elf` the build
must have applied every row, the NRO's registry must hold each one with an empty
destination, and no two ROM copies may overlap. `tests/dist/tables.py BUILD...` (with the
ROM) checks every row's ROM bytes against its SHA-1 and that every range each build zeroed
held the ROM's bytes (`tests/dist/tables.py build/nx-game/cmake build/dev-rom`).

**The budget: five residual strings** in `rom_residual.tsv`, none a pret object with a
symbol to load into. Four are GCC's 16-byte literal pools (`.rodata.cst16`, merged across
objects), one is libc. A change that moves any of them changes its SHA-1 and fails the check
until it is reviewed again.

| Bytes | Where | Why it equals the ROM |
|---:|---|---|
| 64 | `slot_machine.c` | the four local `s16 [8]` initializers of `SpriteCB_DigitalDisplay_RegBonus` and `_BigBonus`, which GCC loads as 16-byte constants: code, like an immediate |
| 66 + 62 | `sprite.c` | the vector constants `1 << 0` to `1 << 31` of `AllocOamMatrix`'s vectorized loop; they equal `gBitTable`, which is loaded from the ROM (the 62-byte string matches at three shifts) |
| 32 | `walda_phrase.c` | GCC folded `sWaldaLettersTable` into two 16-byte constants for a vectorized lookup; the table itself is loaded |
| 48 | newlib `__month_lengths` | the days of the twelve months as `int`, equal to `rtc.c`'s `sNumDaysInMonths` |

The whole-ROM count is 192 bytes, all budgeted. Removing the `slot_machine.c` and
`walda_phrase.c` pools would take a pret patch (`static const` arrays) or literal-pool
support in `romtables.py`; the powers of two and newlib's table are not pret content. The
from-ROM host build keeps one 65-byte run (`gOamData_AffineOff_ObjNormal_8x8`) that the
x86-64 link order makes; the host build is not distributed.

**At each pret bump:** CI has no ROM, so it cannot see a table that a bump or a new patch
adds; regenerate `rom_tables.tsv` from scratch and run `--rom ROM --fail-on-rom` locally.

## D5: the release

- **The audit** (`docs/evidence/d5/audit.md`): all blobs of every commit on every branch
  have no ROM, BIOS or save, no 64-byte run equal to the ROM, and no pret file outside the
  submodule (`tools/dist/history-scan.py`, with a self-test; gitleaks found no secrets).
  Re-run it before anything that could put old history back.
- **The history rewrite** (owner's decision, 2026-12-15, with `git filter-repo`): one
  noreply identity on every commit and patch header, and no Switch user ID, LAN address or
  machine path left in any object or message. Every SHA changed: older SHAs in the docs map
  through `docs/evidence/d5/commit-map.txt`. Only `main` and `p1-build` were force-pushed.
  All pre-rewrite Actions runs and artifacts were deleted, because the runs' metadata still
  showed the old address. Artifacts and logs are kept 14 days; fork pull requests from
  outside contributors need approval before their workflows run.
- **License:** the scoped MIT `LICENSE` covers the files written for this project and
  excludes the pret submodule, `patches/`, `translations/`, the icon and any game-derived
  data (`README.md` says so in both languages).
- **The workflow** (`.github/workflows/release.yml`, `docs/RELEASES.md`): a `v*` tag on
  `main` runs the build, the self-tests and the five-flag leak check, packs the SD zip, the
  ELF zip and `README.txt` (`tools/dist/release.py`) and publishes. The notes are
  `platform/switch/release/NOTES.md`, English then Portuguese, with the own-ROM and
  not-affiliated lines in the dw3 style.
- **Residual risks:** GitHub still serves the pre-rewrite commits by SHA, with the old email
  address, until its garbage collection drops them; only GitHub Support can purge them
  sooner. The owner's machine keeps the old history (local-only branches, worktrees, backup
  bundles): pushing an old branch would bring the old commits back.
