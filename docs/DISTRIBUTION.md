# Distributing the NRO, the dw3-switch way

The owner decided on 2026-12-14 to distribute the NRO publicly, the way
dw3-switch does. The NRO carries the port's code, and the game's content
comes from the player's own ROM when the game runs. dw3 ships its
decompiled code and reads every game file from the player's disc image
(`docs/DISC_SETUP.md`, `docs/RELEASES.md` there). Its release note says:
"No game files are included: bring your own disc. Unofficial fan project,
not affiliated with ...".

## Why today's NRO cannot ship

1. **Some content is still compiled in.** D1 and D2 load the binary assets
   and songs from the ROM. The five patched Latin fonts, English text (D3)
   and some data tables (D4) remain in the NRO.
2. ~~**The icon is the official box art.**~~ Settled: the owner keeps the
   official box art as the icon in public releases too, as an exception to
   rule 1 (2026-12-14). It was first allowed for private
   use only (CLAUDE.md rule 1).
3. **The repo is private.** The owner decided on 2026-12-14 that **this
   repo** becomes the public one (see the pre-public audit in D5). Before
   that, the plan allowed a public repo, or a
   public release repo that holds only code and the NRO.

The decompiled C stays in the NRO, as dw3's does. That is a risk the owner
takes knowingly: the decompilation is derived from Nintendo's code.

## What makes it possible

The game already refuses to run without the USA ROM (sha1 `f3ae0881…`), and
it reads and hashes all 16 MiB at every launch. pret builds that ROM byte
for byte, so every asset sits at a fixed, known offset in it. The NRO
therefore needs only a table of `(symbol, ROM offset, size, sha1)`. At boot
it copies each range from the verified ROM into the asset's array, keeping
the same name and size, so `sizeof` and every use stay as they are. The
offsets and hashes are facts about the ROM, not its content.

## Phases

| Phase | What | Pass when |
|---|---|---|
| **D0** | Measure what the NRO carries. Write a leak checker: which bytes of the NRO equal ROM or pret-asset content, by category (graphics, maps, sound, songs, text, tables), in 64-byte windows. | A baseline report. The checker runs in CI against pret's asset files, with no ROM needed. |
| **D1** | Binary assets from the ROM: every `INCBIN_*` in C and every `.incbin` in the data and sound assembly becomes a same-size array, filled at boot from the ROM. The offset table comes from a dev tool run with the ROM and is committed. | The behaviour gates are unchanged: route log, menus, `--narrow` against mGBA, saves, G2 at 60 fps. The leak checker shows no INCBIN content in the NRO. |
| **D2** | Songs from the ROM (done 2026-12-14). | All 530 sequences verified, zero song bytes detected in the NRO. |
| **D3** | Text: the strings in the data scripts and in C (`_("...")`). The PT-BR translation (`docs/TRANSLATION.md`) becomes our own catalog applied over the text read from the ROM. | The same, for text. |
| **D4** | What remains, such as species, move, item and trainer tables. The owner decides between ROM-loaded and "code-like" data shipped as dw3 ships its tables. | The owner's decision is recorded here. |
| **D5** | Release. The icon stays the official box art (owner's exception). Then:<br>1. **Pre-public audit** of this repo's whole history, which then becomes public:<br>&nbsp;&nbsp;• no ROM, BIOS, save or asset bytes in any commit (leak checker over history);<br>&nbsp;&nbsp;• the evidence screenshots reviewed;<br>&nbsp;&nbsp;• personal data reviewed: commit author emails, home paths, Switch IP and nicknames in docs.<br>2. A tag-driven release workflow modelled on dw3's `switch-release.yml` (NRO + ELF zip + README).<br>3. The own-ROM / not-affiliated note. | A tagged release builds in CI from code alone and runs from a player's ROM. The audit is clean and the owner has flipped the repo to public. |

## Rules for every phase

- The private dev build may keep pret's assets compiled in, for speed and for
  the gates. The release build must not, and the leak checker enforces it.
- Saves stay GBA-layout (rule 5). Nothing about saves changes.
- An asset whose bytes are not found in the ROM fails the table generation,
  so the table is always complete.

## D0: what the NRO carried (2026-12-14, main `feb08ef`)

`tools/dist/leak-check.py TARGET --pret PRET` counts the bytes of an NRO (or
an ELF's allocated sections) that lie in a run of 64 or more bytes equal to
a run of one of pret's asset files: every file an INCBIN, INCGFX or
`.incbin` names (`tools/dist/incbin.py`) and the other binary assets in the
build copy. It needs no ROM, so CI runs it. `--rom ROM` compares with the
whole ROM instead, so songs, text and tables count too; a byte takes the
category of the asset-table range it matches, or else of the ELF symbol it
is in (`--elf`; an NRO's offsets are its ELF's addresses). Two limits: a
file shorter than 64 bytes (most palettes) is found only with `--rom`, where
its neighbours make one run; and anchor blocks that ordinary tables hold
too (under 4 distinct bytes, mostly one value, or counting sequences such
as runs of tile numbers) are not indexed, so the tool does not report
those as leaks.

### How INCBIN became data

- **C.** `tools/pretcc` runs pret's `tools/preproc` on the cpp output, as
  pret's Makefile does. preproc expands `INCBIN_U8/16/32("file", ...)` and
  `INCGFX_U8/16/32("source", ".ext"[, "args"])` (the converted file
  `build/assets/<source><args><ext>`) into initializer lists such as
  `{12u,34u,...}`. The arrays are `const`, so they land in `.rodata`.
- **Assembly.** `tools/asm/pretas data` runs preproc, which inlines every
  `.include`, so the generated `data/layouts/layouts.inc` reaches
  `data/maps.s`. The host assembler then reads each `.incbin` file itself.
  `asm_filter.py` moves `.rodata` to `.data.rel.ro`, so the sound samples
  and map blocks landed there.

### Sites

| Kind | Sites | Where |
|---|---|---|
| `INCGFX_U32` / `_U16` / `_U8` | 4,671 / 1,890 / 1,047 | `src/*.c` and `src/data/**/*.h` |
| `INCBIN_U16` / `_U8` / `_U32` | 219 / 32 / 14 | the same |
| `.incbin` | 1,454 | 882 map layouts (`data/layouts/layouts.inc`, generated), 544 direct sound samples and 25 programmable waves (`sound/*.inc` in `data/sound_data.s`), 3 multiboot images |

The 7,873 C sites name 7,910 files. Counting the assembly, the sites name
9,341 distinct files, 7,871,853 bytes in all.

### The baseline NRO

The NRO from `feb08ef` was 23,429,151 bytes.

| Category | Equal to pret's files | Equal to the ROM |
|---|---:|---:|
| graphics | 3,439,281 | 3,441,081 |
| palettes | 14,832 | 33,167 |
| tilemaps | 226,891 | 236,092 |
| tilesets | 701,356 | 725,061 |
| map layouts and blocks | 648,683 | 649,135 |
| sound samples and cries | 2,384,107 | 2,384,507 |
| songs | (no files) | 587,069 |
| text | (no files) | 824,502 |
| other | 191,700 | 339,297 |
| **total** | **7,606,850 (32.5%)** | **9,219,911 (39.4%)** |
| of them INCBIN'd files | 7,579,666 | 7,660,746 |

"Other" against pret's files is the three multiboot images (`.gba`).
Against the ROM, it is the data tables that keep the GBA layout:
evolution, learnsets, experience, contest opponents, apprentices, and so on.
Structs that hold pointers have a different layout natively, so they match
the ROM only where they hold no pointers.


## D1: INCBIN'd assets from the ROM

### The table

`tools/dist/gen-rom-table.py PRET ROM` looks up every file an INCBIN,
INCGFX or `.incbin` names (9,341 files, 7,871,853 bytes) in the ROM and
writes `platform/dist/rom_assets.tsv`: one line per file with its path in the
build copy, ROM offset, size and SHA-1, and no ROM bytes. 1,848 files are
found more than once (a palette two screens share, a sample and its
`_duplicate`). Each is listed at its lowest offset, which holds the same
bytes. A file not found fails the run. Rerun it after a pret bump or a patch
that changes an asset.

An asset our patches change or add, such as a PT-BR font, is not in the ROM,
so the table cannot list it and the from-ROM build fails on it. Such a file
is our own content: list it in `platform/dist/own_assets.txt` and the
from-ROM build keeps it compiled in, `gen-rom-table.py` skips it, and
`leak-check.py` does not count it as an INCBIN leak. The list was empty at D1. Patch 0110 added five Latin fonts (see D2 below).

### The build option

`-DESMERALDA_ASSETS_FROM_ROM=ON` (`cmake/dist.cmake`) gives `tools/pretcc`
and `tools/asm/pretas` the table, and `tools/dist/romassets.py` rewrites each
site before it is compiled:

- **C.** The cpp output's declaration `static const u16 sFoo[] =
  INCBIN_U16("x");` becomes non-const storage `sFoo__rom` with a zero
  initializer of the same shape (`{[N-1] = 0}`, so `[]` keeps its size), in
  `.bss.romasset`, plus `extern const u16 sFoo[sizeof(sFoo__rom) /
  sizeof(sFoo__rom[0])];` and `.set sFoo, sFoo__rom` in asm. The compiler sees
  `sFoo` as an extern with no initializer. It cannot fold a read of it to
  zero, which it does through an `alias` attribute or a const definition
  (checked with GCC 13 before choosing this). `sizeof`, `const` uses and an
  `ALIGNED(n)` that pret's copy macros check with `_Alignof` stay as they
  were. A static's alias is a local symbol, so its extern is
  `visibility("hidden")`: through the GOT, as `-fPIC` code reaches an extern,
  the assembler names a local symbol by its section plus an addend, and
  AArch64 ld resolves that to the section's start (the first NRO run read the
  first `.data.romasset` object in place of the map popup's frame). An INC
  inside a larger initializer, such as the rows of
  `sTextWindowPalettes[][16]`, the struct members of the trainer hill floors
  or `[MAPPOPUP_THEME_WOOD] = ...`, is located by its designator path. Such
  objects keep their other initializers in `.data.romasset`. A positional
  INC beside a scalar is refused, because brace elision would move it.
- **Assembly.** `.incbin "x"` becomes `.space N` under a local label, and a
  file that has one moves its read-only sections to `.data`.
- **Registry.** Each file of each site adds `{dst, rom_offset, size}` to the
  section `romasset_sites`. That is 9,364 entries, because some files have
  two sites. `platform/main.c` keeps the ROM image the gate read and hashed.
  `rom_assets_fill` (`platform/rom_assets.c`) copies every entry from it,
  and then the image is freed.
- **Checks.** Each file's size and SHA-1 in the build copy must equal the
  table's, or the build fails, so a stale table cannot build.
  `romassets.py --self-test` compiles each declaration shape, fills it and
  reads it back, and checks that `-fPIC` code reaches no static through the
  GOT.

The NRO is always a from-ROM build: the option defaults to ON for the
Switch, since the NRO is what gets distributed. The host build defaults to
OFF and keeps the assets compiled in. The host gates run against a from-ROM
host build (`build/dev-rom`).

### Cost

Measured on the NRO built from this branch, in Ryujinx:

| | Before (`feb08ef`) | From the ROM |
|---|---:|---:|
| NRO file | 23,429,151 bytes | 19,824,671 bytes |
| Image in memory (ELF load segments) | 46.68 MiB | 31.68 MiB |
| Of it, the ROM gate's buffer | 16 MiB, static, for the whole run | none: 16 MiB from the heap, freed after the copy |
| Peak at boot | 46.68 MiB | 47.68 MiB (image plus the ROM image) |
| ROM read and SHA-1 | unchanged | 357 to 379 ms in Ryujinx (`stderr.log` in the run's log folder) |
| Asset copy | none | 9,364 assets, 7,872,743 bytes, 2.8 to 3.3 ms |

The stderr line is `esmeralda: ROM checked in N ms; 9364 assets (7872743
bytes) copied from it in N ms`. Only one ROM image is held at a time: the
gate reads into a heap buffer, the copy reads from it, and it is freed
before the hardware modules start. The steady state is 15 MiB smaller than
before, because the old static 16 MiB buffer is gone. The copied assets
still take the RAM they took as `.rodata`. The sound samples and map blocks
are `.space` in `.data`, so they still take file bytes, as zeros: about
3 MB of the NRO.

### Gates

| Gate | Result |
|---|---|
| `tools/perf-gates.sh build/dev-rom` (from-ROM host build): p1 (`--narrow` byte for byte with the mGBA evidence), g3, g1 route log, menus twice, `ESMERALDA_PPU_CHECK` on route and menus, saves, settings | all PASS; check-saves 32 passed, 0 failed |
| `tools/perf-gates.sh build/dev` (the default host build, assets compiled in) | all PASS |
| `tests/route/run-nx.sh` (from-ROM NRO, Ryujinx) | run log equal to `docs/evidence/g1/run.log` (390 lines), 12 screenshots equal to the host run's |
| `tools/check-saves.sh --nro` | 23 passed, 0 failed |
| G2 (`tools/nx-g2-ab.sh --rounds 3`, base = the `feb08ef` NRO, rom = this branch's) | rom: 3 of 3 PASS, 59.69 to 59.73 fps, p99 16.746 to 16.751 ms, trace the same as the host's; base: 2 of 3 PASS (one p99 17.565). Median work per frame 0.653 ms (rom) and 0.712 ms (base). `docs/evidence/d1/g2-ab-runs.txt` |
| `leak-check.py NRO --pret --fail-on-incbin` | 0 bytes (was 7,579,666) |

### What the D1 NRO still carried (D2-D4)

`leak-check.py NRO --rom ROM --elf ELF` on the from-ROM NRO:

| Category | Bytes equal to the ROM | Phase |
|---|---:|---|
| songs (`mus_*`, `se_*`, `ph_*` sequence data) | 587,068 | D2 |
| text (`*Text*`, `gSpeciesNames`, `gMoveNames`, ...) | 824,416 | D3 |
| other: tables kept in the GBA layout (learnsets, experience tables, egg moves, trainer hill floors, apprentices, ...) | 139,043 | D4 |
| INCBIN categories | 60 | run edges: a table's 64-byte run that ends inside an asset's ROM range, such as a 32-byte counting table equal to `frontier_squares.bin` |
| **total** | **1,550,587 (7.8%)** | |

The categories come from symbol names (`leak-check.py`, `symbol_category`)
and are approximate. A struct with pointers is laid out differently from the
ROM natively, so the `--rom` count misses those parts. They are still
Nintendo content, and the ROM-mode count is a lower bound for D3 and D4.

G2 is sensitive to the host's load. Single runs earlier the same day, while
other agents loaded the host (CPU pressure up to 50%), failed for both NROs.
The baseline control got 55.97 fps, and the from-ROM NRO got 37 to 59.65
fps. The interleaved A/B above ran once the host was quieter.

## D2 completed 2026-12-14 — m4a sequences from the ROM

### Table and build

Run `python3 -I tools/dist/romsongs.py table PRET ROM` after `native-assets`
to regenerate `platform/dist/rom_songs.tsv`. The tool verifies the USA SHA-1
and follows the 8-byte entries of `gSongTable` at ROM offset `0x6b49f0` in
the order of `sound/song_table.inc`. The 80 unused entries point to the
same empty header. The other 530 entries cover 210 music sequences (`mus_*`),
269 effects (`se_*`) and 51 phonemes (`ph_*`). Each song's tracks immediately
precede its header, with four-byte alignment. The table records the song
and voicegroup names, ROM offsets, total size and SHA-1.

The generator assembles mid2agb's sources in one temporary object. GAS
evaluates the labels and records the position of every track `.word`.
The tool reconstructs the GBA pointers and compares **every byte** of each
song with the verified ROM, including the padding and header. Missing songs,
inconsistent voicegroups and differences fail generation. A from-ROM build
repeats the assembly and checks every row against the reconstructed bytes
and SHA-1 without needing the ROM. It links only zeroed storage in `.bss`,
the operand offsets and one 40-byte `romsong_sites` record per song. The
ordinary host build retains the original assembler path.

### Relocation at boot

`rom_assets_fill` reads the songs before freeing the verified image. Each
site describes the tracks, the linked voicegroup, the operand positions
and the expected ROM layout. The loader checks the source range, track
count, voicegroup address, operand bounds and target range.

- **Track commands.** Tracks retain their layout. Each of the 8,380
  unaligned or aligned branch operands becomes a signed displacement for
  `ReadSlotPtr`. Subtract the GBA address of the operand itself from the GBA
  target. Both move by the same amount, so backward jumps and pattern calls
  work at any load address. `memcpy` handles unaligned words.
- **Song headers.** The public song symbol is eight-byte aligned. Copy the
  four header bytes, leave four bytes of padding, then store the linked
  native address of the matching voicegroup at byte 8. For each of the
  2,082 track pointers, subtract the song's GBA start from the ROM pointer
  and add the resulting offset to the native track buffer. The eight-byte
  pointers start at byte 16. The m4a readers and the save layout are unchanged.

### Measurement and checks

The before and after measurements use the same runtime-language catalog
and patch 0110. The earlier D1 baseline predates the five modified fonts.

| Measurement | Before D2 | After D2 |
|---|---:|---:|
| NRO file size | 20,340,767 | 19,681,311 |
| Song bytes matching the ROM in runs of 64+ | 587,068 | 0 |
| Text | 824,417 | 824,417 |
| Other tables | 138,882 | 138,882 |
| Asset ranges including the five patched fonts and run edges | 162,882 | 162,882 |
| **Total matching ROM bytes** | **1,713,249 (8.4%)** | **1,126,181 (5.7%)** |

D2 removes 587,068 ROM-matching bytes and shrinks the file by 659,456
bytes. The complete songs occupy 684,052 bytes in the ROM, including
pointers and short sequences that the 64-byte comparison misses. The boot
log now counts 9,889 assets and 8,392,955 source bytes.

CI runs `python3 -I tests/dist/songs.py PRET` against an in-memory buffer
of reconstructed songs with separate stub voicegroups. It checks all
relocations, a truncated buffer and an invalid jump. The release check is
`python3 -I tools/dist/leak-check.py NRO --pret PRET --fail-on-incbin --fail-on-songs`.
It scans the native track streams and GBA song objects independently of
INCBIN files, using D0's anchors plus exact searches for whole sequences
of every size. This detected all 671,484 bytes of native track streams
in the old NRO (exit 1) and zero in the new one. The INCBIN check reported
zero in both, excluding the five fonts listed in `own_assets.txt`. D3 must
load the original fonts before applying the added glyphs.

- Both host builds passed all six groups of `tools/perf-gates.sh` (32
  save checks each). The from-ROM build passed `tests/translation/run.sh`
  including the PT-BR replays and GDB text coverage checks.
- Both host builds and the NRO under Ryujinx produced byte-identical WAVs
  with `--headless --replay tests/route/first-gym.replay --audio-dump PATH`,
  209,606,570 stereo frames at 65,536 Hz, SHA-256
  `b52103cd6e89c8adce67d5a1d54d5bd4dd57d365787df62b80dc6557fa0296dc`.
- `tests/route/run-nx.sh` in Ryujinx matched both host runs, all 390 log
  lines including the fanfare wait and all 12 screenshots at 191,029 frames.
  The extra NRO run with the WAV dump also matched the prior NRO's audio
  boot and exit messages after stripping timestamps. The device thread
  logged one voice restart in those two runs and two in the first D2 run.
  All three headless runs sent zero frames to the device.
- `tools/check-saves.sh --nro` passed 23 checks with zero failures.
  The host covers the Linux-only kill and path checks skipped on the NRO.
- `tools/nx-g2.sh` passed in handheld mode with the host trace, 59.727 fps
  and 16.812 ms p99 over 7,500 frames. The real-time audio queue reported
  0 underruns and 3,706 dropped audio frames in that segment (5 and 7,646
  over the entire 9,000 frames including startup). The WAV comparison
  measures mixer output before resampling and device queuing.
