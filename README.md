# esmeralda-nx

Pokémon Emerald (USA) compiled natively from the pret/pokeemerald
decompilation: no emulator and no recompiler. pret's C and data run on our
`platform/` layer, which stands in for the GBA hardware. Linux x86-64 today;
a Switch NRO is the target (`PLAN.md`). The game runs only beside the owner's
ROM (`CLAUDE.md` rule 1).

## Build

Needs gcc, CMake ≥ 3.20, Ninja, Python 3, libpng and zlib headers, and
optionally SDL2 for a window (without it the build runs headless only).

```bash
git submodule update --init
cmake -S . -B build/dev -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DCMAKE_PREFIX_PATH=$HOME/.cache/emeraldrecomp/sdl2-2.32.10   # SDL2, optional
ninja -C build/dev
```

The configure step copies the pinned `third_party/pokeemerald` to
`build/dev/pret` and applies `patches/` (`docs/PATCHES.md`). The build runs
pret's own rules for its tools and assets, compiles the 310 `src/*.c` with
`-Werror=pointer-to-int-cast,int-to-pointer-cast,int-conversion`, assembles
`data/*.s` and the songs with the native layout (`docs/DECISIONS.md` D1), and
links `build/dev/esmeralda`, a position-independent executable. ccache is
used when it is installed.

## Run

```bash
export ESMERALDA_ROM="/path/to/Pokemon - Emerald Version (U).gba"   # sha1 f3ae0881…
build/dev/esmeralda                       # window: arrows, Z = A, X = B,
                                          # Enter = Start, Backspace = Select, A/S = L/R
build/dev/esmeralda --headless --frames 1200 --press START@600 --screenshot title.png
```

Frames are 284 x 160 (16:9): the overworld draws real map tiles and NPCs in
22-dot margins on each side, and every other screen is the GBA's 240 x 160
between black bars (`docs/WIDESCREEN.md`). `--narrow` gives the GBA's 240 x
160 frames, which is what the mGBA comparisons use. In the game, the OPTION
menu's second page (L or R) holds SCREEN, FILTER (Switch), LANGUAGE,
SPEED STEP and button remapping. They live in `settings.txt` beside the
executable (`--settings PATH`). ZL/ZR step down/up from 1× to 8×. X opens
the region map with the PokéNav and Y opens the bag in the field. START
then UP from the first entry selects QUIT GAME. See `docs/NEXT.md`.

`--help` lists the options: `--shot N:PATH` writes frame N as PNG, `--press
KEYS@N[:H]` holds keys (`START`, `A+B`) from frame N for H frames, `--dump
N:PATH` writes palette RAM, VRAM, OAM and I/O after frame N, `--save PATH`
names the 128 KiB flash save (raw GBA layout, as mGBA writes it; default
`$ESMERALDA_SAVE`, else `emerald.sav` beside the executable), `--rtc-fixed
SECS` starts the cartridge clock at a fixed Unix time that runs with emulated
time, `--audio-dump PATH` records the sound as a 65536 Hz WAV, `--mute`
silences it. The clock otherwise follows the host's, plus an offset kept in
`<save>.rtc`.

`--replay SCRIPT` plays an input replay from a clean start: a script that
waits on the game's state (the map, a flag, a battle's end) instead of
counting frames, walks to tiles with a path planner and fights battles on its
own (`platform/replay.h` has the language). `tests/route/run.sh [--twice]`
plays `tests/route/first-gym.replay`, New Game to the Stone Badge, headless;
`--twice` checks that two runs log the same lines and draw the same
screenshots. `tests/route/run.sh --menus` plays `tests/route/menus.replay`
instead: from a clean start it opens and closes every screen a player
reaches before the first gym (start menu, PCs, mart, battles with the bag
and a switch, nickname, signs, wall map and clock). `--replay-out DIR` gets
the run log and the screenshots. A headless run draws only the frames a
screenshot reads. `tests/route/run-nx.sh` plays the same route in the Switch
NRO under Ryujinx and checks that its run log and screenshots are the Linux
build's, byte for byte. `--trace PATH` logs every frame in which the screen,
map, position or width changed.

`tools/evidence/p1.sh` regenerates `docs/evidence/p1/`, and
`tools/evidence/g3.sh` regenerates `docs/evidence/g3/` and checks the
widescreen frames (`tools/check-margins.py`). `tools/oracle/`
builds an mGBA frame dumper with the same options; `tools/oracle/README.md`
says how to compare.

## Status

Boots through the copyright screen, the intro and the title screen to the
main menu and Professor Birch's new-game speech, pixel-identical to mGBA on
the checked frames (`tools/oracle/README.md`), and plays a new game through
the naming screen and the truck to Littleroot Town and the player's house
(`docs/evidence/p1/`). Sound plays through SDL2 (the m4a
engine and the PSG, uehlbran's C translation and modules); it has not been
compared with mGBA's yet. Saves are the cartridge's flash image: an mGBA
save continues here and a save written here continues in mGBA
(`tools/check-saves.sh`, `docs/evidence/g4/`). The file is replaced
atomically, also on FAT (temporary file, fsync, remove, rename), and a save
interrupted by a crash is recovered at the next start.
