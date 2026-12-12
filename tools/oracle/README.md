# mGBA oracle

mGBA running the owner's ROM is the expected output (CLAUDE.md rule 3).
`build.sh` builds libmgba (static, no frontends) with `COLOR_16_BIT` and
`mgba_frames`, which takes the native binary's options (`--rom --frames
--shot N:PATH --press KEYS@N[:H]`) and uses mGBA's HLE BIOS. Run the native
binary with `--narrow` for these comparisons: its default frames are 284
wide (`docs/WIDESCREEN.md`).

`match_frames.py NATIVE_DIR MGBA_DIR` finds, for each native frame, the mGBA
frame that matches it best and how many pixels differ.

## Frame numbering

The native build runs game code in no emulated time, so it never has the lag
frames the GBA has while a scene loads. Native frame N shows mGBA frame N+k,
and k grows at each load: +13 on the copyright screen, +44 through the intro,
+47 on the title screen after START at native 600 / mGBA 644. Scripted
presses must be shifted by the k of the scene they land in. Because the RNG
advances once per V-Blank, lag frames also change random choices (the intro
shows Brendan natively and May in mGBA after native frame ~1190).

## Known oracle difference

Brightness decrease (BLDCNT effect 3) differs by one 5-bit step in green and
blue: mGBA's `COLOR_16_BIT` `_darken` (`src/gba/renderers/software-private.h`)
computes on the shifted channel values, so `(a - a * y / 16) & mask`
truncates differently from GBATEK's per-channel `I - I * EVY / 16`, which the
native PPU follows. White darkened by 7 is (18, 18, 18) natively and (18, 17,
17) in mGBA. The main menu's unselected box shows this (6656 pixels). A
hardware test would settle which is right.

## Results (2026-12-12)

- No input, native frames 10-1180 every 10: 118/118 identical to mGBA.
- START at 600: native frames 700-1500 every 25 (title sequence, title
  screen): 33/33 identical.
- START at 600, START at 1150, A at 1300 (NEW GAME): Birch's speech, native
  frames 1350-2400 every 50: identical; main menu frames 1200-1300 differ
  only by the darken rounding above.
