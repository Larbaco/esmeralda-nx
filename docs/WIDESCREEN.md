# Widescreen (G3, G7)

Frames are 284 x 160. The overworld fills all of it: real map tiles and NPCs
in a 22-dot margin on each side of the GBA's 240 columns. Battles fill it
too: the scene goes on into the margins and the text box and the menus reach
both edges (Battles, below). Every other screen (intro, title, menus, bag,
party, summary, the Pokedex page after a catch, evolution) is the GBA's 240
x 160 between black bars. SCREEN = GBA in the OPTION menu's port page
(`docs/FEATURES.md`), or `--narrow` for one run, gives the GBA's 240 x 160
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
number. One exception, by design: in a battle, the text box's border moves
out to the frame's edges, so the box's outer columns (rows 112-159, columns
0-15 and 224-239) show its fill instead. Widescreen is presentation only. The RNG, object events and timing
do not depend on it, so an input replay plays the same game at either
width.

## The view (platform/ppu.c)

The PPU draws a line of `ppu_line_width()` dots. Line 0 of each frame decides
whether the frame is wide (`ppu.h`, "The wide view"):

- **Wide**: the game has shown a wide view (`ppu_wide_show`) that has not
  been hidden or run out since, the BG mode is 0, and a BG still draws
  margins (a BG with a wide map draws none once its screen base or size has
  changed). The margins go through the same layer, window and blend steps
  as the screen:
  - each text BG draws in them what the view says: its wide map, or its own
    map in VRAM read on past the screen's edges (wrapping at the map's width,
    as the GBA reads it across the screen), or nothing (transparent). Either
    map is scrolled by the BG's own HOFS/VOFS plus a bias per BG and margin,
    so H-Blank scroll effects (battle transitions, the battle intro) carry
    into the margins, and each margin can start its tiles at its own outer
    edge;
  - OBJs are drawn across the whole line; OAM X from 262 up reads as
    negative instead of from 256 (an OBJ at 256-261 is in the right margin,
    and draws nothing on the GBA's 240 dots in either reading);
  - only OBJs on the GBA's 240 dots spend the OBJ cycle budget, so it runs
    out at the same OBJ as on the GBA;
  - a margin dot is inside WIN0/WIN1 when the nearest screen edge dot is.
    The field's WIN0 is the whole screen, so the margins show every layer;
    a battle transition's bars that reach the edge go on into the margin.
- **Narrow**: the GBA's 240 dots between black bars.

A frame never switches mid-frame. The game hides the field's wide maps when
the field is torn down (`CleanupOverworldWindowsAndTilemaps`, every exit to
a menu or a battle) and when it is set up again; it shows them from the
field's V-Blank handler. A battle shows its view from its V-Blank handler
for the next frame only (`until_vblank`), so it ends with the battle's
screen. Those happen behind a fade to black, so the switch between widths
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

## Battles (patch 0090)

The battle's V-Blank handler (`VBlankCB_Battle`) shows the wide view for the
next frame while BG0 is still set up as the battle's and holds the text
box (`ShowBattleWideView`, `platform/battle_view.c`). The Pokedex page
after a catch keeps the battle's V-Blank handler but sets up its own BGs
without BG0, so it stays pillarboxed; so do the bag, the party, the summary
and the naming screen, which have their own handlers. Every switch is on a
black frame, or on a faded one whose margins are black.

- **The scene** (BG1-BG3: the environment, the intro's grass, the move
  animations' backgrounds, the level-up banner) reads its own maps in the
  margins; BG1 draws nothing there while the level-up box is up (Gaps). The environment's map is 64 tiles across: the platforms' half and
  a half of plain rows (one tile a row in every environment's map), which
  the intro slides through. So the platforms slide in through the margins
  during the intro, and at rest the margins show the rows' own tiles. After
  a catch the battle scrolls BG3 to its plain half (`gBattle_BG3_X` 256);
  read on past the screen, the margins would show the platforms' tips
  (column 29 rows 6-9, column 0 rows 12-13), so there they read the plain
  half 24 dots in from the screen's edges.
- **A move's own background** (patch 0093: PSYCHIC, NIGHT SHADE, THUNDER,
  GUILLOTINE...) replaces the environment in BG3's first screen block, and
  the second block keeps the environment's right half. While one is loaded
  BG3's margins extend the move's picture instead of reading on past the
  screen (`PlatformBattleViewMoveBg`, `platform/battle_view.c`): a block
  that repeats (every 32 columns or fewer) wraps at 256 dots, as the GBA
  shows these backgrounds when an animation scrolls them; when only the 30
  columns the GBA shows repeat (PSYCHIC: columns 30-31 hold other tiles),
  their pattern repeats; a picture that does not repeat (CRUNCH's vignette,
  HYPER FANG's rays) is mirrored at the screen's edges, with no seam.
  FISSURE's map fills both blocks and reads its own. The PPU margin kinds
  are `PPU_MARGIN_OWN_WRAP` and `PPU_MARGIN_OWN_MIRROR` (`platform/ppu.h`).
- **The text box and the menus** (BG0) reach both edges. The first time
  the battle's V-Blank handler shows a new copy of the box in BG0's buffer,
  each box row's two outer columns on each side (the border: the message
  box's two border tiles, the action and move menus' one plus a column of
  fill) move out to a wide map, and the cells they leave take the fill of
  the column inside them, unless a window or a cursor has been put there
  since. The buffer goes to VRAM in the same V-Blank, so the box changes
  only in wide frames: the evolution scene loads the same box and stays
  narrow, with the GBA's box. The left
  margin reads the moved columns from x -22, the right margin to x 261:
  284 is 35.5 tiles, so each margin has its own bias (left 510, right 18)
  that starts its tiles at the frame's outer edge, and the half tile falls
  inside the box's fill, where a tile row is one colour across. No tile of
  the border is cut. The windows (text, menu items, cursors) stay where the
  GBA puts them: the text starts 38 dots from the box's left edge instead
  of 16.
- **Healthboxes, Pokemon and trainers** stay where the GBA puts them, in the
  center 240 columns, so the GBA's picture is unchanged and the boxes are
  as readable as on the GBA. OBJs are drawn across the whole line, so what
  slides in from off screen (the wild Pokemon and the platforms in the
  intro, the player's healthbox, the trainer's party balls, the player and
  the trainer leaving) is seen in the margins on its way.

The battle transitions run on the field, whose view is the field's: their
H-Blank scroll and window effects carry into the margins as before (G3).

## Checking it

`tools/evidence/g3.sh` plays `tools/evidence/g3_route.py` (a new game to
Littleroot, both houses, Route 101's first battle and a wild battle in the
grass, Oldale, the start menu, Oldale's west edge; 29,600 frames) four
times: once with `--trace`, then the default run with `--wide-debug`, a
reference run with `--wide-check` (the field redraws its whole wide view
from the map grid every frame) and a `--narrow` run. It captures every
second frame of every walk and every frame around each width change (2,413
frames), runs `tools/check-margins.py` on them and copies 27 checkpoint
frames to `docs/evidence/g3/`. The checks:

| Check | Pass when |
|---|---|
| center | the wide frame's center 240 columns equal the `--narrow` frame (in a battle, but for the box's outer columns) |
| pillarbox | a narrow frame's bars are black |
| undrawn | a wide frame's margins have no cell the field never drew |
| garbage | a wide frame's margins equal the reference run's |
| switch | at each width change, one side is a black frame |
| scroll | walking sideways, a margin shows what the GBA's own columns show once the camera gets there |

`garbage` and `scroll` fail on a build whose ring keeps stale columns (a test build
that never drew the new right-hand column), so the checks cannot go blind.

### Battles (G7)

`tools/evidence/g7.sh` plays both replays: `tests/route/menus.replay` (21
battles: the first one, wild ones with the bag, a catch and its nickname, a
party switch, running away, the rival) and `tests/route/first-gym.replay`
(55 battles to Roxanne, an evolution among them). A `--trace` run finds the
battles, from 160 frames before `CB2_InitBattle` (the transition on the
field) to the return to the field, and every width change; a default run
with `--wide-debug` and a `--narrow` run capture every second battle frame
of the menus replay and every sixth of the route, and every frame within 3
of a width change. `tools/check-battle-margins.py` checks them, and the
checkpoints in `tools/evidence/g7_checkpoints.txt` go to
`docs/evidence/g7/`, the wide frame beside the narrow one. This
is a host check; in Ryujinx `tests/route/run-nx.sh` compares the first-gym
route's screenshots with the host's.

| Check | Pass when |
|---|---|
| center | the center 240 columns equal `--narrow` (in a battle, outside the box's outer columns) |
| pillarbox | a narrow frame's bars are black |
| wide | a battle frame showing the text box is wide |
| undrawn | no magenta (an undrawn wide map cell) in a wide frame's margins |
| border | the box's outermost tiles are the GBA's, whole at the frame's edges, and not also at the GBA's edges |
| switch | at each width change, one side is black or the wide side's margins are |

Since patch 0095 the field's view ends when a battle resets its BGs, a frame
earlier, on a black frame.

The checks found one fault on the way: widening the text box as it was
loaded also widened the evolution scene's box, which stays narrow, so the
route's evolution lost its border (`center`, 2 frames). The box is now
widened from the battle's V-Blank handler, only in wide frames. A box
faded to black does not count as shown: after a catch the battle turns
wide while its BGs are still black, with black margins.

## Cost

A wide frame draws 284 dots instead of 240, 18% more PPU work (the PPU is about 96%
of a headless run's CPU time), about 0.23 ms per wide frame on the host. The field
ring's own work (a few dozen metatiles per step, a 12 KiB copy per frame) is below
the noise. The Switch pays the same 18% of PPU time on field and battle frames. G2
still passes with 72% battle frames and a battle frame at 284 wide
(`docs/NX_GAME.md`, "Performance"); the owner measured 59.726 fps with no frame over
17.5 ms on the OLED.

### Battles beyond the routes

`tests/wide-battles2/run.sh` (the `wide-battles2` gate) plays each case's replay three
times (trace, wide with `--wide-debug`, `--narrow`) from fixtures that
`tools/save-fixture.py` makes from the menus replay's save at test time (built Pokémon
from pret's tables, a continue warp, flags, items, money; no save is committed), and
checks the battle frames with `tools/check-battle-margins.py`; non-battle screens get a
black-bars check. `tools/evidence/wide-battles2.sh` keeps the wide frame beside the GBA
one.

| Case | Script | What it covers |
|---|---|---|
| Move animations with their own background | `case-anim.sh` | every background a battle loads (PSYCHIC, NIGHT SHADE, THUNDER, SKY ATTACK, GUILLOTINE, FISSURE...), SURF's wave, HYPER BEAM |
| Double battle | `case-double.sh` | the effectiveness icons follow the target cursor (foe, partner, other foe, back) |
| Level-up banner past column 240 | `case-levelup.sh` | an EXP. SHARE holder never sent in; the banner slides in through the right margin |
| Safari Zone | `case-safari.sh` | entrance, grass, the Safari menu, GO NEAR, BALL, RUN |
| Battle Frontier | `case-frontier.sh` | Tower, Factory (rental, swap), Pike (four rooms, a double), Arena (judging), Palace, Pyramid (floor, bag), Dome (card, tree) |
| Partner multi battle | `case-multi.sh` | Steven at the Space Center, the multi party screens |
| Contests | `case-contest.sh` | Lilycove, five rounds, results, ribbon, back to the lobby; the lobby's paintings |

What the cases found, so nobody repeats the mistakes:
- **Move backgrounds (patch 0093).** `LoadMoveBg` replaces the environment in BG3's
  first screen block; read on past the screen, the margins showed the second block
  drawn with the move's tiles. New PPU margin kinds `PPU_MARGIN_OWN_WRAP` and
  `PPU_MARGIN_OWN_MIRROR`. boot.log: `scene: battle: move background N, BG3 margins ...`
  (N is pret's `BG_*`).
- **Native crashes**, each a read the GBA makes through NULL into its BIOS: a double
  battle as the session's first cry (patch 0066), running from a Pokémon with a shadow such
  as WINGULL (0067), HYPER BEAM's eighth orb animation read from the next table in the ROM
  (0068), leaving a contest's results (0069).
- **Battle Arena (0094).** The referee box, drawn over the message box and erased back,
  left the GBA's border beside the moved one; BG2 shares BG1's buffer there and its second
  block showed the Arena's windows in the right margin.
- **Screens that stay wide by mistake (0095).** Screens entered from the field without its
  teardown (contest results and paintings, the Factory's rental and swap screens) kept the
  field's wide view and showed their sprites in the bars; resetting the BGs now ends it.
- **The level-up box (0091).** The stat box is on BG1, whose battle map is 256 dots across,
  so the left margin read BG1's own map on past the edge and showed the box's right border
  again; BG1 draws nothing in the margins while the box is up (boot.log: `scene: battle:
  level-up box, BG1 margins empty`).
- **The START menu** was rebuilt wider at its first UP/DOWN; it now opens 10 tiles wide
  (`docs/FEATURES.md`, "Controls").

## Gaps

Battles:

- Screens opened from a battle stay pillarboxed: the bag, the party and
  the summary, the Pokedex page after a catch, the naming screen, and the
  evolution scene after a battle (with the GBA's text box).
- Checked on the two replays and on `tests/wide-battles2` (below). Link battles need
  a link and are not run; the trade evolution is not run.
- A window that reaches the GBA's right edge on BG1 or BG2 ends there, as
  the GBA puts it: the level-up box (BG1 columns 18-29) and the level-up
  banner (BG2 columns 18-29) have the scene beside them in the right
  margin. BG1's map is 256 dots across, so read on past the screen's edges
  its left margin would show the box's right border again; while the box is
  up BG1 draws nothing in the margins (patch 0091). BG2's map is 512 dots
  across and does not wrap in the frame. The box is checked in the menus and
  first-gym replays (`tools/evidence/g7.sh`) and the banner by
  `tests/wide-battles2/case-levelup.sh`.

Field:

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
