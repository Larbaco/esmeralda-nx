# Widescreen (G3)

Frames are 284 x 160. The overworld fills all of it: real map tiles and NPCs
in a 22-dot margin on each side of the GBA's 240 columns. Every other screen
(intro, title, menus, bag, party, summary, battle) is the GBA's 240 x 160
between black bars. `--narrow` gives the GBA's 240 x 160 frames.

## Width

284 is 16:9 at 160 lines (160 x 16 / 9 = 284.4) rounded to an even number,
so the margins are equal: 22 + 240 + 22. It scales by 4.5 to 1278 x 720 on
the Switch's 1280 x 720 panel, one column short of each edge. 288 (24-dot,
tile-aligned margins) would be 1296 at that scale and need cropping or
letterboxing; nothing in the design depends on 8-dot alignment, so the
tighter fit wins.

## The invariant

Columns 0-239 of every frame are exactly the GBA's frame: the center crop of
a wide frame equals the `--narrow` frame of the same run at the same frame
number. Widescreen is presentation only. It changes no game state the game
logic reads (no RNG use, no object spawn or despawn, no timing), so an input
replay plays the same game at either width.

## The view (platform/ppu.c)

The PPU draws a line of `ppu_line_width()` dots. Line 0 of each frame decides
whether the frame is wide (`ppu.h`, "The wide view"):

- **Wide**: the game has shown wide BG maps (`ppu_wide_show`) and not hidden
  them since, the BG mode is 0, and a mapped BG still has the screen base it
  had when shown. The margins go through the same layer, window and blend
  steps as the screen:
  - a text BG with a wide map reads its margin dots from it, scrolled by the
    BG's own HOFS/VOFS plus a bias, so H-Blank scroll effects (battle
    transitions) carry into the margins; every other BG is transparent there;
  - OBJs are drawn across the whole line; OAM X from 262 up reads as
    negative instead of from 256 (an OBJ at 256-261 is in the right margin,
    and draws nothing on the GBA's 240 dots in either reading);
  - only OBJs on the GBA's 240 dots spend the OBJ cycle budget, so it runs
    out at the same OBJ as on the GBA;
  - a margin dot is inside WIN0/WIN1 when the nearest screen edge dot is.
    The field's WIN0 is the whole screen, so the margins show every layer;
    a battle transition's bars that reach the edge go on into the margin.
- **Narrow**: the GBA's 240 dots between black bars.

A frame never switches mid-frame. The game hides the wide maps when the field
is torn down (`CleanupOverworldWindowsAndTilemaps`, every exit to a menu or a
battle) and when it is set up again; it shows them from the field's V-Blank
handler. Those happen behind a fade to black, so the switch between widths
is a black frame either way. SoftReset hides them too.
