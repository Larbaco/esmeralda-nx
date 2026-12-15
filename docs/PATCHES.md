# pret patches

`third_party/pokeemerald` is pinned (`patches/PRET_PIN`) and never edited.
`tools/apply_patches.sh` copies it to the build copy (`build/<dir>/pret`) and
applies `patches/*.patch` in order; CMake runs it on every configure (a no-op
when the pin and the patches are unchanged). The approach and the script come
from the owner's dw3-switch (MIT).

Every change is guarded by `PLATFORM_NATIVE` (assembly: `.ifdef
PLATFORM_NATIVE`) where it differs from the GBA build, or is a plain type fix
that means the same on both (`uintptr_t` for a pointer-sized integer).

## Editing patches

```bash
tools/patch-workspace.sh              # work/pret: pin + patches as commits
cmake -S . -B build/dev -G Ninja -DPRET_DIR=$PWD/work/pret -DPRET_APPLY_PATCHES=OFF
# edit and commit in work/pret, build build/dev, then:
tools/patch-workspace.sh --export     # work/pret commits -> patches/*.patch
```

## Scanners

Two classes of pret code are harmless on the GBA and hang or crash natively,
and two scripts list their sites in the patched copy (`build/dev/pret/src`):

- `tools/scan-vblank-loops.py`: loops that wait, inside one call, for the
  DMA3 queue that the V-Blank interrupt drains (natively frames pass only in
  `VBlankIntrWait`). Exits 1 when a loop has no frame boundary.
- `tools/scan-freed-screen-state.py`: screens that free their state while
  their V-Blank callback, sprite callbacks or CB2 still read it (the GBA
  reads its BIOS through NULL). A heuristic: each open site is reviewed once
  and listed in the script with the reason it is left (all after the first
  gym). Exits 1 on a new unreviewed site.

A NULL access the scanners do not model (0062) shows up only when a replay
reaches it: `tests/route/menus.replay` opens every screen before the first
gym.

## Series

| Patch | What and why |
|---|---|
| 0001 GBA memory, registers and DMA as host objects | The GBA regions are host arrays and the address macros are `u8 *`, so integer use of an address does not compile; `DmaSet` and `DmaStop` go to the platform DMA (DMASAD is 32 bits, and a stop must disarm the channel); `include/platform/native.h` is the game's whole view of the platform |
| 0002 read bytecode pointers slot-relative | D1: every reader of a 4-byte pointer inside a script (event, battle, AI, anim, field effect, `trainerbattle`) goes through `ReadSlotPtr` |
| 0003 64-bit clean game code | Every site the `-Werror` cast flags report, plus the masked and `(u32 *)&` sites they cannot see: split pointers in task/sprite data use `PackPtr32`, window tile data is pointer-sized, `struct Task` has room for the structs laid over `data[]` |
| 0004 hardware-only code paths | m4a without ARM code or sound DMA, librfu without an adapter (its timer polls cannot end natively), no multiboot delay loop |
| 0005 save seam | The flash keeps the GBA layout; save.c reads and writes it through GBA-layout images that the generated converter fills (`include/platform/save_seam.h`, `platform/save_seam.c`) |
| 0006 data layout | `slotptr` emits bytecode pointers slot-relative (operand kinds follow the C readers; `tools/asm/check_bytecode_operands.py` checks battle, battle AI and contest AI); C-read structs in the data (map events, songs, music players, voices, the special and command tables) get the native layout; `SPECIAL_*` are local constants (a PIE cannot take a 16-bit word from another object) |
| 0007 frame boundary and busy waits | `WaitForVBlank` waits in `VBlankIntrWait`, where the native frame runs; no `IntrMain` copy; `SampleFreqSet` does not wait for a VCOUNT that never comes |
| 0008 V-Blank waits and the naming screen | Loops that wait for the V-Blank interrupt's work (the DMA3 queue) wait in `VBlankIntrWait` (`SPIN_WAIT_FOR_VBLANK`): the new game's first map load, the diploma and Rayquaza scenes; the naming screen skips its sprite and V-Blank callbacks in the frame it frees their state (the GBA reads its BIOS through NULL there) |
| 0010 RamScript CRC | `CalculateRamScriptChecksum` CRCs the 1000 bytes from `data` to the end of `struct RamScript`, not `sizeof(struct RamScriptData)` (1000 on the GBA, 999 natively), so a Mystery Gift script survives the move between mGBA and native (`docs/SAVE_LAYOUT.md`) |
| 0030 battle transitions' freed data | `IsBattleTransitionDone` frees the transition's data while most transitions' V-Blank callbacks, which read it, stay installed until the battle's init clears them a frame later; it clears the callback first (the GBA reads its BIOS through NULL there). Found by the G1 route's first wild battle on Route 101 |
| 0031 a chosen Pokemon with no party order | `BtlController_EmitChosenMonReturnValue` copies a three-byte party order that six callers pass as NULL (the trainer AI choosing its next Pokemon among them); only link multi battles read those bytes, and they pass a real order. Zeros instead of the GBA's BIOS bytes. Found by the G1 route at Route 102's Rick |
| 0032 menu setup loops and the DMA3 queue | The bag, the Pyramid bag, the summary screen and mail build their screens in a loop inside one CB2 call, and a step waits for the DMA3 queue that the V-Blank interrupt drains; natively the loop waits in `VBlankIntrWait` while a BG copy is queued (as 0008 does for the map load). Found by the G1 route at Wally's catch tutorial (his bag) |
| 0033 battle animations without an argument | `playanimation` and `playanimation_var` read a u16 argument through a script pointer that the macro leaves NULL for animations that don't use it; a zero instead of the GBA's BIOS halfword. Found by the G1 route in Roxanne's battle |
| 0034 V-Blank callbacks that outlive their screen's data | The trainer card, the cable car and the slot machine free their state while their V-Blank callback, which reads it, stays installed until the next screen replaces it; each clears the callback with the data (the screen has faded out; the GBA reads its BIOS through NULL there). Found by the G1 route closing the trainer card; the cable car and slot machine have the same shape (a scan of pret for this pattern) and are not run by the route. The berry blender has it too, plus a read of the freed data in its own CB2, and is left for a later patch |
| 0020 widescreen field BG margins | The field camera keeps a 64-tile-wide ring of BG1-BG3 entries for the columns beside the GBA screen, drawn when its 32x32 buffers are and handed to the platform from the field's V-Blank handler; columns past the 7-column connection border come from the connected map; set-up and teardown hide the wide view (`docs/WIDESCREEN.md`) |
| 0021 widescreen field sprites stay visible in the margins | Object events, their field effects and the rotating gates are culled 22 dots further out (`FIELD_VIEW_MARGIN`, 0 on the GBA and with `--narrow`); spawning is unchanged |
| 0060 every screen set-up loop waits for the DMA3 queue | `SPIN_WAIT_FOR_DMA3` (`include/platform/native.h`) is the body of a set-up loop: it waits in `VBlankIntrWait` while a BG copy is queued. It replaces 0032's four inline copies and covers the loops `tools/scan-vblank-loops.py` finds besides them: the party menu (from the start menu; it hung there), the region map, the berry tag, the Pokeblock case and feed scene, the easy chat screen. The scanner exits 1 on an unguarded loop |
| 0061 the naming screen's sprites go with its data | Its exit frees `sNamingScreen`, which its sprite callbacks read; nicknaming a caught Pokemon returns to `BattleMainCB2`, which animates them until the battle ends (the GBA reads its BIOS through NULL on a black screen). The exit resets the sprites. Found by `tests/route/menus.replay` |
| 0062 the box cursor and a NULL held Pokemon | Every cursor move in the PC's box screen sets the held Pokemon's sprite priority through `movingMonSprite`, NULL when nothing is held (the GBA's write lands in its BIOS). Skipped when nothing is held. Found by `tests/route/menus.replay` |
| 0063 the box screen's frame after its data is freed | `Task_ChangeScreen` frees `sStorage` inside `RunTasks`; the rest of `CB2_PokeStorage`'s frame, the sprite callbacks and `VBlankCB_PokeStorage` still read it. That frame skips them and clears the V-Blank callback, as 0008 does for the naming screen. Found by `tests/route/menus.replay` leaving the PC |
| 0064 the union room's list tasks and 8-byte pointers | The search and listen tasks keep one or two list pointers at the start of `data[]` and the link group at `data[2]`/`data[4]`, inside the pointers when they are 8 bytes: the link group replaced the low bits of the child list's address and the search task, which `InitUnionRoom` starts in every Pokemon Center, wrote its player records wherever that pointed (depending on the load address; one run in six crashed in the sound engine, its jump table overwritten). The index follows the pointer size. Found by `tests/route/menus.replay` failing its second run |
| 0065 the Fly map's frame after its data is freed | `CB_ExitFlyMap` frees `sFlyMap` inside `CB2_FlyMap`, which then animates the destination icons, whose callback reads `sFlyMap` (the GBA reads its BIOS through NULL); that frame ends after the callback, the screen faded out. Leaving the Fly map crashed, on a destination or with B. Found by the QoL W3 FLY test |
| 0066 no cry player before a session's first cry | `gMPlay_PokemonCry` is NULL until a cry plays; stopping the cry or asking whether one plays read through it (teaching a TM over a move from the bag before any cry closes the summary screen with `StopCryAndClearCrySongs`). Natively there is nothing to stop and nothing playing. Found by the QoL W3 summary test |
| 0090 battles fill the widescreen frame | `VBlankCB_Battle` shows the wide view for the next frame while BG0 is set up as the battle's and holds the text box (not under the Pokedex page after a catch). The first time it shows a new copy of the box it widens it in BG0's buffer: each box row's two outer columns on each side move to a wide map that BG0's margins read from the frame's edges, and the cells they leave take the fill beside them where no window or cursor sits; the buffer goes to VRAM in the same V-Blank, so the box changes only in wide frames (the evolution scene stays narrow with the GBA's box). BG1-BG3 read their own maps in the margins, BG3 its plain half after a catch. Nothing changes with `--narrow` (`docs/WIDESCREEN.md`, Battles) |
| 0091 the level-up box stays out of the battle's margins | The level-up box is on BG1, whose battle map is 256 dots across, 28 fewer than the wide frame: read on past the screen's edges, the left margin showed the box's right border at the frame's left edge (the owner's OLED run, 2026-12-15). While the box's corners are in BG1's buffer or its map in VRAM, BG1 draws nothing in the margins (`PlatformBattleViewShow`'s `no_margins`), and the first frame of each box logs `scene: battle: level-up box, BG1 margins empty`. Nothing changes with `--narrow` |
| 0100 the port's settings, as the game sees them | `include/platform/port_settings.h`: the port's own settings (SCREEN, FILTER) and their values as numbers, value 0 the original game, and the calls the game makes; the platform keeps them in `settings.txt`, never in the save (`platform/settings.h`, `docs/NEXT.md`) |
| 0101 the OPTION menu's second page, the port's settings | L or R turns to a PORT OPTION page and back; the game's page keeps its options, CANCEL, positions, keys and pixels. The port page draws its rows as the game's ON/OFF rows, in its font; LEFT/RIGHT set a value at once (`PlatformSettingSet`); a setting the host does not use is faded and skipped. Each page's cursor is in task data the menu leaves unused (7, 8) |
| 0110 the Portuguese glyphs | `Ã ã Õ õ` in the five Latin fonts (code points 0x2F-0x32, blank in every font and unused by pret), their widths, and their charmap lines. Each is its base letter with the tilde of `ñ`/`Ñ` moved on top, so it matches the font. The English game never prints them: pixels do not change. Made by `tools/translation/glyphs.py write`; `check` keeps the patch and the tool in step (`docs/TRANSLATION.md`) |
| 0111 the language predicate | Introduces the language header used by 0112–0118. Patch 0151 switches these branches to the runtime setting. |
| 0112 a foreign POKéMON's adjective follows its name | `HANDLE_NICKNAME_STRING_CASE` and `B_BUFF_MON_NICK_WITH_PREFIX` copy "Wild " or "Foe " before the nickname; with `PortLanguageIsPtBr()` the same string goes after it ("ZIGZAGOON selvagem usou…"); the catalog writes `sText_WildPkmnPrefix` as ` selvagem` |
| 0113 stat changes say the verb before the adverb | a stat change buffers "sharply" and then "rose!"; with `PortLanguageIsPtBr()` `ExpandBattleTextBuffPlaceholders` appends them in the other order ("aumentou muito"). The code that fills the buffers is unchanged |
| 0114 the Pokédex category follows POKéMON | `CopyMonCategoryText` joins "SEED" and "POKéMON"; with `PortLanguageIsPtBr()` it is "POKéMON SEMENTE". It serves the Pokédex page, the starter labels and the Battle Factory |
| 0115 the Pokédex shows meters and kilograms | `PrintMonHeight` and `PrintMonWeight` print "1,7 m" and "6,9 kg" in the English page's columns (the data is decimeters and hectograms) |
| 0116 a berry's name follows FRUTA | `GetBerryCountString` and the link battle's ENIGMA BERRY write "FRUTAS CHERI", not "CHERI BERRIES" |
| 0117 a berry's size in centimeters | the berry tag screen prints "2,0 cm", not inches |
| 0118 the nickname screen's title | the title is the species' name and then `gText_PkmnsNickname`'s first 15 bytes; with `PortLanguageIsPtBr()` the title is expanded with the species in `{STR_VAR_1}` ("Apelido de WURMPLE?") |
| 0150 language setting | LANGUAGE on PORT OPTION, stored in settings.txt with English as the default |
| 0151 runtime language | The shared `PortLanguageIsPtBr()` predicate for 0112–0118 and text lookup |
| 0152 text readers | Redirects copy, expansion, sizing, printing and direct readers. Localizes the port page and redraws it on language changes. |
| 0153 catalog includes | The generated address pairs sit beside the original definitions. The assembler exposes translated script labels without changing the bytecode. See `docs/TRANSLATION.md` section 2. |
| 0154 move display buffer | The fallback move phrase plus punctuation and EOS can exceed the original 16 bytes. The display buffer has 32 bytes while the packet fields retain their original lengths. |
| 0160 controls | Extend the platform API with the speed step, button bindings, field shortcuts, event logging and a clean quit request. |
| 0161 OPTION controls | L/R arrow in the header, SPEED STEP, the two-button swap screen and RESET BUTTONS, in both languages. |
| 0162 field shortcuts and quit | Let the field handle X/Y under the START movement rules. START lists QUIT GAME last, so the original entries keep their indices, in one 10-tile window from the first frame (logged as `scene: start menu: N entries, 10 tiles wide`), and the quit prompt starts on NO. |
| 0170 ROM text | With `ESMERALDA_MARK_TEXT`, preproc marks encoded assembly strings and Braille for the native ROM filter. The fishing dot gets static storage on native targets so boot can fill it. See D3 in `docs/DISTRIBUTION.md`. |
| 0180 music tempo | At speed N (ZL/ZR) the V-Count and V-Blank handlers run `m4aSoundVSync` and `m4aSoundMain` in one frame of N (`PlatformSoundEngineRuns`, frame.c's sound clock), so the sound keeps the GBA's tempo and pitch in real time; the fanfare counters and the battle sound-effect timeouts (`Cmd_end`, `Cmd_waitsound`, `IsBattleSEPlaying`) count those frames, so a fanfare is heard whole and an effect is not stopped early; the other frames step only the players' fades (`m4aSoundFadesOnly`), so a warp's music fade takes the game's frames. Every frame runs the engine at 1x (`docs/NEXT.md`, "Music at every speed") |
| 0190 the QOL page | OPTION's third page: R turns forward through the game's page, PORT OPTION and QOL, L back. One OFF/ON row per QoL toggle (`sQolOptionRows`), in both languages; the header gains `PORT_SETTING_QOL_*`, `PORT_EFFECT_*` and the boot.log calls. The port page's values go through `PortText`, so the game's ON/OFF read SIM/NÃO in Portuguese |
| 0191 L/R turn the bag's pocket | With `qol_bag_pockets_lr=on`, `GetSwitchBagPocketDirection` takes L and R as it does in BUTTON MODE LR; with L=A only R. Logged as `qol: bag pocket` |
| 0192 the move effectiveness icon | With `qol_move_effectiveness=on`, the move menu draws an icon after each name from the target's types and the type chart (no abilities), against the default target or the highlighted one while choosing a target; logged as `qol: effectiveness` (`docs/NEXT.md`, QoL W1) |
| 0193 the QOL page's field, text and battle rows | Eight more rows on 0190's page (their settings before the bindings). A row may have more than two values (BAR SPEED shows the one in effect), and the page scrolls: seven rows show, arrows mark the rest. `PlatformQolEvent` logs a `qol:` action |
| 0194 instant text, hold A/B | INSTANT TEXT: `RunTextPrinters` prints on to the next wait, scroll or pause in one frame. HOLD A/B TEXT: message waits and `waitbuttonpress` also take A or B held, at the key repeat's pace (`TextAdvancePressed`) |
| 0195 bar speed, modern Exp. Share | BAR SPEED: `MoveBattleBar` takes 4 steps a frame (FAST) or all (INSTANT), returning the bar's last value before -1 as the original does. EXP. SHARE ALL: `Cmd_getexp` gives every Pokemon not sent in half the EXP, held item or not (not Eggs, not an in-game partner's); the ones sent in get what they would with no Exp. Share |
| 0196 run indoors, B toggles running, the Repel prompt | RUN INDOORS lifts the map header's no-running flag (tiles that stop running still do). B TOGGLES RUN: on foot with the Running Shoes a B press turns running on or off for the session. REPEL PROMPT: when a Repel wears off and the bag has one, a field task asks to use another (`src/port_qol.c`, the port's own source, native only) |
| 0197 PC: B drops | In MOVE POKEMON, B with a Pokemon held on an empty box slot places it, as PLACE does |
| 0220 the QOL page's W3 rows, part one | Eight more rows on 0190's page for W3 items 1 to 8 (their settings before the bindings), OFF by default: HMs FROM BAG, SURE BITE, SUMMARY IV/EV, R SWAPS BIKE, REPEAT MEDICINE, FAST NURSE, B TO RUN, R: LAST BALL |
| 0221 sure bite | With `qol_sure_bite=on` every cast on a map with fishing Pokemon bites: A during the dots goes to the bite, the line waits for A with no timeout, one round. The Pokemon is the game's roll. `qol: sure bite, rod N` |
| 0222 R swaps the bike | With `qol_bike_swap=on`, R while riding swaps the Mach and Acro Bikes at the next step boundary, through the game's avatar transition: the bag's bike changes in its slot and the registered item follows, as Rydel's swap writes them. Not in an Acro trick, a forced move, on rails or a muddy slope. `qol: bike swap to ITEM` |
| 0223 HMs from the bag | With `qol_hm_from_bag=on`, `checkpartymove` and the Surf check fall back, when no Pokemon knows the move and the bag has its HM, to a Pokemon that can learn it, else the first that is not an Egg; FLY and FLASH join the party menu's actions. Badge checks are the game's. `qol: hm from bag, move N` |
| 0224 repeat medicine | With `qol_repeat_medicine=on`, a medicine, Rare Candy or PP item used from the field bag returns to the party menu while the bag has another (`Task_ClosePartyMenuAfterText`), after an evolution too. `qol: repeat medicine, item N` |
| 0225 fast nurse | With `qol_fast_heal=on` the nurse's scripts run as they are, but her question is answered YES unseen, and her hand-over line, bow and farewell are skipped (`callstd`, `message`, `applymovement`; data/ is not edited). `qol: fast heal...` |
| 0226 B moves the cursor to RUN | With `qol_b_to_run=on`, B in a wild or Safari action menu moves the cursor to RUN, after the doubles partner's cancel. `qol: b to run, N` |
| 0227 R throws the last ball | With `qol_last_ball=on`, R in a wild action menu sends the BAG action with a ball (the last thrown this session, else the pocket's first); the engine removes it and takes the bag's path, or prints the box-full message. Not trainer, link, Frontier or Pyramid battles. `qol: last ball, item N` |
| 0228 the summary's IVs, EVs and nature colors | With `qol_summary_ivs=on` the skills page colors the stats a nature raises red and lowers blue, A cycles STATS, IVs and EVs (the title tab says which; text in `src/port_qol.c`), and HIDDEN POWER's icon shows its type from the IVs. `qol: summary view N` |
