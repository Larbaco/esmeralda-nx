# Widescreen (G3)

Frames are 284 x 160. The overworld fills all of it: real map tiles and NPCs
in a 22-dot margin on each side of the GBA's 240 columns. Every other screen
(intro, title, menus, bag, party, summary, battle) is the GBA's 240 x 160
between black bars. SCREEN = GBA in the OPTION menu's port page
(`docs/NEXT.md`), or `--narrow` for one run, gives the GBA's 240 x 160
frames; a change in the menu takes effect from the next frame.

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
number. Widescreen is presentation only. The RNG, object events and timing
do not depend on it, so an input replay plays the same game at either
width.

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

## The field (patch 0020)

The field camera (`src/field_camera.c`) draws the map into three 32x32-entry
BG buffers, a ring 16 metatiles across: 15 on screen and one the scroll
uses. The wide view needs 21 columns during a step (22 dots each side plus
the step's 16), so the camera keeps a second ring of BG1-BG3 entries 64
tiles across. Map column `pos.x + j` sits at tile column
`(sWideTileOffsetX + 2j) % 64` for j in [-3, 19), in the same rows as the
buffers; every other column holds `FIELD_VIEW_UNDRAWN`. Its x offsets take
the same steps as the buffers' offsets, modulo 64 tiles and 512 dots instead
of 32 and 256, so the ring scrolls with BGxHOFS plus a bias of 0 or 256.

The ring is drawn when the buffers are: the whole view (`DrawWholeMapView`),
the slices after a camera step (the new column or row, and on a sideways
step the columns its scroll can bring into a margin; the column that left is
forgotten), a changed metatile (`CurrentMapDrawMetatileAt`, even outside the
GBA's 16 columns) and a door frame (`DrawDoorMetatileAt`). The field's
V-Blank handler hands it to the PPU with the scroll registers, the moment
the buffers' DMA reaches VRAM, so margins and screen change on the same
frame.

The backup layout keeps 7 columns of each connected map; the wide view can
need 3 more. `FieldViewMetatileIdAt` reads those from the connected map that
covers them, with the current map's tilesets, as the border copy does.

## Sprites (patch 0021)

Object events, their field effects (shadows, grass, reflections) and the
rotating gates are culled 22 dots further out on each side, so an NPC walks
on into a margin instead of vanishing at the GBA screen's edge. Object
events still spawn and despawn over the GBA's map range, since a spawned
NPC runs its movement and uses the RNG.

## Checking it

`tools/evidence/g3.sh` plays `tools/evidence/g3_route.py` (a new game to
Littleroot, both houses, Route 101's first battle and a wild battle in the
grass, Oldale, the start menu, Oldale's west edge; 29,600 frames) four
times: once with `--trace`, then the default run with `--wide-debug`, a
reference run with `--wide-check` (the field redraws its whole wide view
from the map grid every frame) and a `--narrow` run. It captures every
second frame of every walk and every frame around each width change (2,396
frames), runs `tools/check-margins.py` on them and copies 27 checkpoint
frames to `docs/evidence/g3/`. The checks:

| Check | Pass when | Result |
|---|---|---|
| center | the wide frame's center 240 columns equal the `--narrow` frame | 2396/2396 |
| pillarbox | a narrow frame's bars are black | 63/63 |
| undrawn | a wide frame's margins have no cell the field never drew | 2333/2333 |
| garbage | a wide frame's margins equal the reference run's | 2333/2333 |
| switch | at each width change, one side is a black frame | 29/29 |
| scroll | walking sideways, a margin shows what the GBA's own columns show once the camera gets there | 1280/1280, lowest 0.926 equal |

`garbage` and `scroll` fail on a build whose ring keeps stale columns (a test
build that never drew the new right-hand column: 573 and 68 failures).

## Cost

Host, x86-64 RelWithDebInfo, headless, the G3 route (29,600 frames, 17,939
of them wide), user CPU time of 10 interleaved pairs on a 16-core machine
other jobs kept at load 15:

| | median | range |
|---|---|---|
| `--narrow` | 40.1 s (1.36 ms/frame) | 38.7-42.5 s |
| widescreen | 44.3 s (1.50 ms/frame) | 42.8-49.8 s |
| difference per pair | 4.0 s: 0.23 ms per wide frame | 0.17-0.47 ms |

The PPU is the limiter: timing `ppu_render_line` in a throwaway build gave
39.5 of 41.1 s in a narrow run, about 96%. A wide frame draws 284 dots
instead of 240, 18% more, which predicts 0.24 ms per wide frame. The field
ring's own work (a few dozen metatiles per step, a 12 KiB copy per frame)
is below the noise. The Switch pays the same 18% of PPU time on field
frames (P9 measures it).

## Gaps

- An NPC in the map column 3 left of the camera despawns as a step to the
  right starts, while up to 6 dots of it (14 of a 32-dot sprite) are still
  in the left margin, for up to 6 frames. Despawning later would change
  game state.
- Weather sprites (rain, snow, ash, sandstorm, fog, clouds) are placed and
  wrapped within the GBA's 240 columns. No map before the first gym has
  weather sprites.
- A non-object sprite the field parks at OAM X 256-261 would show in the
  right margin. None appears on the route.
- Window effects past the screen edge follow the nearest edge dot: right for
  the field's full-screen WIN0 and the battle transitions on the route,
  untested for a cave's Flash circle.
- The connected-map lookup beyond the 7-column border is exercised only at
  Oldale's west edge (6 dots of Route 102).
- Two field effects follow sprite visibility: an NPC splashing in flowing
  water in a margin plays its sound, and underwater bubbles in a margin live
  until they leave it, which can shift later sprite slots. Neither is on the
  route; neither uses the RNG.
