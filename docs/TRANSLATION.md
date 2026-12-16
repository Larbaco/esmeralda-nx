# Translation: Brazilian Portuguese (pt-BR)

English and Brazilian Portuguese ship in one executable. Open OPTION, press
L or R, then select LANGUAGE and press LEFT or RIGHT. The page redraws
immediately. In Portuguese the row is IDIOMA. Both choices always read
ENGLISH and PORTUGUÊS. The default is English.

All four waves cover 170,504 of 170,504 source words (100%). Of 17,070
covered strings, 14,708 have a catalog entry. The other 2,362 intentionally
keep their original text. Coverage includes kept names and labels. The catalog also contains a separator between
two placeholders (`gText_Var1DotVar2`) outside the word inventory.

```bash
cmake -S . -B build/dev -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DCMAKE_PREFIX_PATH=$HOME/.cache/emeraldrecomp/sdl2-2.32.10 -DPRET_APPLY_PATCHES=ON
ninja -C build/dev
tools/build-nx.sh                      # build/nx-game/esmeraldanx.nro
# Set ESMERALDA_ROM to the owner's USA ROM for all replays.
tests/translation/run.sh build/dev
tools/perf-gates.sh build/dev
```

The former `-DESMERALDA_LANG=pt-BR` build and `apply_patches.sh --lang`
were retired. For a headless run pass `--settings PATH` with a line
`language=pt-BR`. The usual settings file also accepts `language=en`.
Replays otherwise start with the defaults.

## Owner's decisions (2026-12-14)

- **Language choice** is a runtime option. The NRO loads the English text
  from the verified ROM at boot. The same symbol addresses feed the runtime
  overlay (D3 in `docs/DISTRIBUTION.md`).
- **Code patches for natural Portuguese are allowed.** Examples are word
  order ("ZIGZAGOON selvagem usou…"), stat messages, and boxes where a word
  does not fit, such as MOCHILA in the battle menu. They apply to PT-BR
  only, and the English game does not change.
- **Terminology:** the Brazilian Portuguese of the TCG, GO, UNITE and the
  anime, as the glossary does now. Our own translation is used where none
  exists, and noted in the glossary.
- **The naming screen gets no ã/õ keys.** Names keep the original game's
  letters, so a save shows the same in mGBA.

## 1. Inventory

`tools/translation/extract.py inventory` reads pret at the pin. Words are
counted without escapes (`\n \p`) and `{CODES}`. 17,484 strings are in the
tree (7,954 `.string` blocks, 9,317 `_("...")`, 213 region map names). Not
counted: 414 that are not text (76 Japanese-only, the rest digits, dashes,
bare codes such as `{PLAYER}`) and 2,246 that stay as pret has them (species,
trainer and default names, the keyboard's letters).

| Source kind | strings | words | kept as is (strings/words) |
|---|---:|---:|---:|
| Map scripts (data/maps/*/scripts.inc) | 4,357 | 77,753 |  |
| Common scripts (data/scripts, data/event_scripts.s) | 535 | 6,994 |  |
| Trainer and NPC speech (data/text/trainers.inc, match_call.inc, apprentice.inc) | 1,746 | 31,612 |  |
| Other data/text/*.inc (intro, TV, contest, tent, berries...) | 1,274 | 19,717 | 18 / 18 |
| UI strings (src/strings.c) | 1,593 | 4,876 | 51 / 51 |
| Battle messages (src/battle_message.c, battle_main.c) | 531 | 1,826 | 2 / 2 |
| Item names and descriptions | 618 | 3,236 |  |
| Move names and descriptions | 708 | 3,596 |  |
| Ability, nature and ribbon text | 245 | 603 |  |
| Pokedex entries and categories | 774 | 10,752 |  |
| Species names | 0 | 0 | 386 / 387 |
| Trainer names and classes | 66 | 99 | 1,756 / 1,806 |
| Easy Chat words | 998 | 1,147 |  |
| Match Call, union room, trade, credits, decorations | 936 | 4,509 | 8 / 8 |
| Place names (region_map_sections.json) | 212 | 426 |  |
| Hard-coded strings in other src/*.c and src/data/* | 231 | 1,000 | 25 / 86 |
| **Total to translate** | 14,824 | 168,146 | 2,246 / 2,358 |

For scale, 168,000 words is a long novel's length. 46% of it is in the maps'
scripts, 19% more is trainer, Match Call and apprentice speech.

## 2. Runtime overlay

`tools/apply_patches.sh` applies the series and runs `tools/translation/apply.py`
in the build copy. Changes to the catalog invalidate its stamp. In an editable
patch workspace CMake generates the same ignored includes on configure.
Patches 0150–0153 leave pret's English strings and fixed-size arrays intact.
The existing 0110 fonts work for either selection.

- **C** — 6,585 records. Each defining source or header includes a generated
  table at the end, where even file-local symbols are visible. The compiler
  resolves expressions such as `gMoveNames[MOVE_TACKLE]`,
  `gItems[ITEM_POTION].name`, ability and type names, trainer classes,
  berries and Pokédex categories with each target's real strides and offsets.
  The PT-BR side is an independent, terminated byte array encoded by pret's
  preprocessor. This also avoids truncating longer battle phrases to the
  English 17-byte type-move rows. Patch 0154 gives the scratch buffer for
  the phrase, exclamation mark and terminator 32 bytes. Testing all 18
  types took at most 20 bytes in Portuguese and 18 in English. Each
  `BattleMsgData` packet stays 64 bytes. A new source file needs a matching include
  as in 0153. Patches 0157–0159 and 0163 extend this to the PokéNav, trade,
  gifts, Berry Blender, Berry Program and Union Room. The generator diagnoses
  a missing include.
- **Scripts** — 7,912 records. Generated `.global` declarations expose the labels
  to the table in `strings.c`. Patch 0156 gives `mystery_gift.s` its own
  list for the 20 labels defined outside `event_scripts.s`. No script operand changes.
  `message` and `ShowFieldMessage` already feed the resolved pointer to
  `StringExpandPlaceholders`.
- **Places** — 212 records. The key is the name pointer in
  `gRegionMapEntries[MAPSEC_…]`. jsonproc shares some names. All 16 duplicate
  addresses currently resolve to the same Portuguese bytes as their peers.

`platform/language.c` returns the source pointer unchanged in English. The
first PT-BR lookup builds a 32,768-slot index (256 KiB of BSS on both 64-bit
targets). The game thread hashes a `uintptr_t` and probes linearly, comparing
full addresses. A miss passes through, including RAM buffers, user text and
already translated pointers. Both sets have process lifetime. The setting
changes only the next read. Existing pixels and buffered strings can remain
until redrawn. Save layout and the naming keyboard stay unchanged. As in the
former PT-BR build, the game can initialize editable strings such as new PC
box names in the chosen language. Switching never rewrites existing names.

The menus replay under a temporary host linker wrapper measured 5,754 calls
in 93,087 frames, 1,934 of them hits. A lookup happens once per input string
or substituted fragment, outside the glyph loop.

| Reader | Calls | Hits |
|---|---:|---:|
| AddTextPrinter (all parameterized printers) | 2,686 | 514 |
| StringCopy (also StringAppend) | 1,327 | 617 |
| BattleStringExpandPlaceholders (template and substitutions) | 687 | 275 |
| StringExpandPlaceholders | 611 | 275 |
| GetStringWidth (alignment and layout) | 321 | 191 |
| StringLength | 55 | 15 |
| DrawOptionMenuChoice (copies and recolors a private buffer) | 42 | 39 |
| DynamicPlaceholderTextUtil_ExpandPlaceholders | 14 | 8 |
| StringCopyPadded | 11 | 0 |

The audit also covered player-name and multibyte helpers, the Battle Dome's
direct class-name loop, Bad Egg and the Mystery Event's fixed-count copy.
No measurement on the Switch is implied by the host counts. An exhaustive
host probe switched EN → PT-BR → EN across all 5,750 rows, checked English
pointer identity and PT-BR bytes, and confirmed a second lookup leaves
translated pointers alone.

## 3. Catalog

`translations/pt-BR/*.tr`, one record per pret string:

```
@ gText_Birch_AndYouAre
< And you are?
> E você, quem é?
```

- The key follows pret: the `.string` label (`gText_Birch_AndYouAre`,
  `LittlerootTown_Text_WaitPlayer`), the symbol of a `_("...")`
  (`gText_Yes`; `src/battle_message.c:sText_GoPkmn` for a static), a symbol and
  its path in the initializer (`gItems[ITEM_MASTER_BALL].name`,
  `gMoveNames[MOVE_TACKLE]`), `MAPSEC_X.name` for the region map. A global
  keeps its key if pret moves it between files. `pretscan.check_unique`
  proves the keys unique on the whole tree.
- `<` lines are the English the translation was made from, split after each
  `\n \l \p` like pret's `.string` lines. `extract.py fill` writes them from the
  tree, so a translator writes `@` and `>` only. `>` lines are joined.
- A record whose `<` text differs from pret's is stale: `apply.py` refuses it
  and the build fails with the key. A key pret no longer has is the same.
- `% var NAME=dots` gives the fit checker the width of a placeholder;
  `% profile=NAME` picks another window; `% placeholders=any` allows another
  set of `{CODES}`.
- The generator rejects a character the patched charmap cannot print and
  a `{CODE}` the English has and the translation lacks. Codes that carry
  a position or a time (`CLEAR_TO 56`, `PAUSE 32`) are
  compared by name, so a translation can move them.
- `translations/waves.txt` assigns strings to waves, `keep` marks text that
  stays, `slice` marks what the playable slice needs (files, or the records of
  `w1-ui.tr`/`w1-battle.tr`).
- `tests/translation/roundtrip.py` writes all 17,484 strings back as themselves
  and as changed text, and reads both back.

## 4. Fonts: Ã ã Õ õ

pret's charmap has every other letter Portuguese needs (á à â ç é ê í ó ô ú and
the capitals, ª º, `“ ”`, `…`). It has no `ã õ Ã Õ`. In all five Latin fonts
(normal, small, short, narrow, small narrow) the code points 0x2F-0x32 are
blank and nothing in pret uses them. **Patch 0110** draws the four glyphs
there, adds their widths to `src/fonts.c` and the lines to `charmap.txt`:

| char | code | drawn as |
|---|---|---|
| Ã | 0x2F | `A` with the tilde of `Ñ` |
| ã | 0x30 | `a` with the tilde of `ñ` |
| Õ | 0x31 | `O` with the tilde of `Ñ` |
| õ | 0x32 | `o` with the tilde of `ñ` |

The tilde is the one Game Freak drew, in each font's size, moved onto the base
letter (`tools/translation/glyphs.py show` prints all twenty). Widths are the base
letter's. The patch is the tool's output on the pin; `glyphs.py check` keeps
them in step. The from-ROM build recreates these rows
and widths at boot using the base letters in the ROM. The English game
never prints the codes: `perf-gates.sh` passes
with the patch in the default build.

A name or nickname with one of them shows as a blank gap in mGBA and in an
unpatched build (the codes are blank glyphs there). The save layout does not
change. The keyboard intentionally omits them.

## 5. Fit

`tools/translation/fit.py` places each translated string the way the text
printer does (one run of glyphs per line; `\n`, `\l`, `\p` end a line; widths
read from the patched `src/fonts.c`) and compares it with the window it is
printed in (`translations/fit-profiles.txt`, one profile per window):

- the message box holds 208 dots (27 tiles; the longest line in pret's maps is
  exactly 208) and shows two lines, a third scrolls in with `\l`;
  `\n` after the second line is a failure;
- the main menu's entries 208, its error box 208 x 2; CONTINUE's labels 52 and
  60; the start menu 48; the option menu's labels 92 and a row's choices share
  94; the naming title 128, its key hints 234 in the small font; battle
  messages 208, the action prompt 112, the action menu 96; the map name popup
  80 in the narrow font; type names 6 letters, move names 12, categories 11;
- a character the charmap cannot print, a dropped or extra `{CODE}`.

Placeholders take the width of their usual value (`{PLAYER}` 36, a name of ten
letters 60); a record or a rule gives another (`% var STR_VAR_1=59`). A
foreign POKéMON's name is the widest prefix plus ten letters.

**The profiles are checked against pret.** `fit.py --english --slice` runs the
English text of the slice through the same profiles: 394 of 394 pass. A
profile that failed pret's own text would be wrong. The translation passes the
same profiles (14,709 catalog records, 0 reported problems, including the unprofiled records described below).

## 6. Waves

By what a player sees first. Words, strings in the tree, and how much of each wave the
catalog has (a string kept as pret has it, like a species name, counts as done in
`coverage.py`; the right-hand columns count only text a translator wrote):

| Wave | strings | words | `coverage.py` before / after | translated text, strings / words |
|---|---:|---:|---|---:|
| 1. Intro, menus, battle UI (`strings.c`, `battle_message.c`, the intro, save, nurse, mart, PC, SURF) | 2,246 | 7,391 | 303 str, 1,081 words (15%) / **100%** | 2,184 / 7,285 |
| 2. Littleroot to Rustboro scripts, common scripts, place names, trainers of Routes 102-104 and 116, the PROFILE MAN | 984 | 14,979 | 241 str, 3,234 words (22%) / **100%** | 984 / 14,979 |
| 3. Items, moves, abilities, natures, Pokédex, trainer classes, berries, ribbons | 3,821 | 20,962 | 1,253 str, 1,307 words (6%) / **100%** | 2,581 / 19,672 |
| 4. Everything else: later maps, trainer speech, TV, Match Call, apprentices, contests, Frontier, Easy Chat, credits | 10,019 | 127,172 | 0 / **100%** | 8,959 / 125,963 |

The 12 strings of the PROFILE MAN moved from wave 4 to wave 2 (`waves.txt`): `tests/route/menus.replay`
prints them, so a first-hour player reads them. The record of how wave 3 was written: moves, abilities and
items took Bulbapedia's Brazilian Portuguese term where it exists and fits; the rest are `own`
(`translations/pt-BR/glossary.md` has the families). The Pokédex's 386 entries are re-told in four lines, not
translated word for word, and every length is converted to metric.

`tools/translation/coverage.py` prints this table and the slice row. A wave is done when every string has
a `>` text, fits, and `trace-report.py` finds none of its strings untranslated in a replay of the route
that reaches them: `tests/translation/run.sh` runs that on `first-gym.replay` and `menus.replay` (0 strings
untranslated in the 233 and 320 they print).

**Windows.** 1,525 of the 14,709 catalog strings have no fit profile: the labels and messages of screens that
size themselves (menus, the Battle Frontier, Pokénav, Wonder Cards, the union room), which `fit.py --lint-width`
checks only against the English width. Each has to be sized from pret's window templates, with the
checker's `--english` run as proof the profile is the game's (`translations/fit-profiles.txt`
lists the `use` and `var` rules).

## 7. Tools

| Tool | What |
|---|---|
| `extract.py inventory\|dump\|show\|todo\|fill` | the extractor: every string with its key; what to translate; the English lines |
| `apply.py` | validates the catalog and generates the runtime tables |
| `fit.py [--english] [--slice]` | the fit checker; exit 1 on a failure |
| `coverage.py` | the share translated per wave and for the slice |
| `glyphs.py write\|check\|show` | the font glyphs of patch 0110 |
| `trace-text.sh`, `trace-report.py` | gdb logs every string a replay prints; the report says which are not in the catalog |
| `tests/translation/run.sh` | tool checks, Portuguese replays and English source traces |

## 8. First playable slice

In the catalog: the main menu and its errors, PROF. BIRCH's speech, the naming
screen's labels, the start menu, saving, the OPTION menu (its original page),
every script line of the truck, LITTLEROOT TOWN, both houses, the lab, ROUTE 101
and OLDALE TOWN, the texts of a wild battle (appearing, `O que MUDKIP fará?`,
the four actions, move and type labels, damage, effectiveness, fainting, EXP,
levelling, learning, fleeing, status, stat changes), the starters' moves
(TACKLE, GROWL, SCRATCH, POUND, LEER) and categories, the POKéMON CENTER and MART
lines, item pickup lines, and the 104 Hoenn place names.

- `tests/translation/slice.replay` plays title to OLDALE TOWN in 6 s on the
  host, taking `docs/evidence/ptbr/s*.png`: title, main menu, Birch's speech,
  the naming screen, MOM at the truck (`MÃE:`), the start menu, the option
  menu (`OPÇÕES`), ROUTE 101, the starter bag, the first battle and its menus.
  `õ` is in the speech's last page (`investigações`), `ã` in `MÃE`, `Ã Õ` in
  `OPÇÕES`.
- With the integrated waves, the runtime replay matches the former static
  PT-BR build byte for byte for all 21 slice screenshots, 65 menu screenshots
  12 first-gym screenshots and 21 wave 2 screenshots, plus all four logs.
  The earlier images in `docs/evidence/ptbr` predate some translations and wide battles.
- `tools/perf-gates.sh` checks the English route against the original
  evidence. The English text traces for the slice, first gym and menus
  reported zero untranslated catalog candidates. These traces classify
  source symbols. Screenshot comparisons test what the player sees.

Choices that cost something and are worth a look:

| Where | Choice |
|---|---|
| battle menu | `MOCHILA` in the narrow font (42 dots in the normal font, a column of 40; was `BOLSA`) |
| option menu | `VEL. DO TEXTO`, `ANIM. BATALHA`, `LENTO / MÉD. / RÁP.` (92 dots for labels, 94 for three choices) |
| types | `FANTAS`, `ELÉTR.`, `PSÍQ.` (6 letters); `LUTA`, `VENENO`, `TERRA`, `TREVAS` are official alternates that fit |
| foreign POKéMON | `ZIGZAGOON selvagem`, `MUDKIP inimigo`: patch 0112 puts the adjective after the name |
| stat changes | `ATAQUE de MUDKIP aumentou muito!`: patch 0113 puts the verb before the adverb |
| the rival's parents | `gText_Son` is `nosso filho`, `gText_Daughter` `nossa filha`: the possessive is in the noun |
| the player's gender | nothing that addresses the player takes a gendered ending |

## 9. Wave 4 (2026-12-15 to 2026-12-16)

| Catalog area | Strings | Source words |
|---|---:|---:|
| Dewford, Brawly, Granite Cave and Routes 105–106 | 143 | 2,389 |
| Routes 107–109, the beach and Seashore House | 134 | 1,549 |
| Abandoned Ship | 56 | 686 |
| Slateport City, museum, harbor, Battle Tent and interviews | 266 | 5,614 |
| Route 110 and Cycling Road | 105 | 1,450 |
| Trick House, all eight challenges | 146 | 1,920 |
| Mauville, New Mauville and the Game Corner | 137 | 2,465 |
| Mauville's old man and his stories | 148 | 1,530 |
| Route 117 and Day Care | 95 | 1,087 |
| Verdanturf and Battle Tent rules | 72 | 1,777 |
| Routes 111–114, desert, Glass Workshop and trainers | 280 | 3,928 |
| Fallarbor and its Battle Tent | 59 | 1,262 |
| Meteor Falls, Steven and Route 115 | 82 | 1,217 |
| Mt. Chimney, cable car and Jagged Pass | 90 | 1,275 |
| Lavaridge, hot springs and Flannery | 69 | 1,366 |
| Route 118 and Good Rod | 38 | 461 |
| Route 119, the Weather Institute and the rival | 113 | 1,644 |
| Fortree and Winona | 78 | 1,402 |
| Roulette, Giddy and Trick House answer menus | 45 | 223 |
| Routes 120–121 and the Devon Scope | 110 | 1,208 |
| Safari Zone and expansion | 44 | 695 |
| Route 123 and trainers | 68 | 702 |
| Mt. Pyre, both legends | 76 | 1,469 |
| Lilycove City, rival, hall, harbor, museum and stores | 270 | 5,295 |
| Magma and Aqua hideouts | 90 | 1,422 |
| Sootopolis size records and both brothers | 16 | 280 |
| Routes 124–125, shard trader and Shoal Cave | 98 | 1,319 |
| Mossdeep, Gym, Space Center and wireless game instructions | 184 | 3,227 |
| Seafloor Cavern, Route 128, Cave of Origin and Sky Pillar | 56 | 1,261 |
| Sootopolis and Juan | 136 | 2,652 |
| Trainers on Routes 126–128 | 85 | 912 |
| Pacifidlog | 34 | 605 |
| Routes 129–134 and the currents | 121 | 1,339 |
| Victory Road and Wally | 54 | 650 |
| Ever Grande, Elite Four, Wallace and Hall of Fame | 36 | 1,012 |
| Birch's Pokédex ratings | 25 | 308 |
| Move tutors | 41 | 838 |
| Lilycove lottery | 15 | 207 |
| Secret Bases, furniture, visitors and field messages | 97 | 1,228 |
| Berry Blender and Blend Master dialogue | 62 | 931 |
| Lilycove ladies and quizzes | 51 | 591 |
| Contest Hall registration, rules and announcements | 76 | 1,301 |
| Contest effects, commentary, link results and paintings | 236 | 1,245 |
| Cable Club and wireless reception | 76 | 1,139 |
| Mystery Gift, event tickets and islands | 47 | 1,033 |
| S.S. Tidal | 48 | 660 |
| Trainer Hill | 27 | 538 |
| Match Call encounters and rematch requests | 71 | 1,908 |
| Personal calls from trainers | 64 | 2,854 |
| Frontier records by phone | 70 | 1,727 |
| Family, rivals, leaders, Elite Four and other special calls | 112 | 3,164 |
| Match Call profiles | 312 | 1,292 |
| PokéNav landmarks | 42 | 91 |
| Trade menu, Mystery Event and gift messages | 27 | 128 |
| Berry Blender and Berry Program | 39 | 207 |
| Dynamic Pokémon News bulletins | 12 | 674 |
| Union Room dialogue, trade board and activity labels (three animated dot messages retained) | 210 | 1,443 |
| TV shows, interviews, Secret Base Secrets and Gabby and Ty | 382 | 9,064 |
| Battle Tower apprentices | 288 | 9,371 |
| Battle Tower lobby, battle rooms and partner candidates | 456 | 5,718 |
| Battle Pyramid and Battle Pike | 305 | 4,559 |
| Battle Palace, Arena, Dome and Factory, and the Frontier Brains | 483 | 6,640 |
| Battle Frontier lounges, gates, outside areas and move tutors | 300 | 6,496 |
| Decorations, Exchange Service Corner and credits (113 names retained) | 355 | 2,168 |
| Easy Chat words | 999 | 1,154 |
| **Wave 4** | **8,959** | **125,963** |

These counts include rematches and the trainers in `data/text/trainers.inc`.
Dewford's expressions use two Easy Chat words. The field profiles reserve
150 dots for each such phrase. The existing replays stop at the first Gym,
so they cannot verify dialogue on these maps. The field checks include
separate widths for the 36 story titles and actions in Mauville.
`tests/translation/frontier_lists.py` expands all 1,024 possible lists of
banned species in the Battle Tent rules using the names in pret.
`tests/translation/contests.py` checks all 48 effect descriptions a second
time in the Move Relearner’s narrow font, all 25 category and rank captions
in the Contest Hall and 21 combinations of crowd reactions and their subjects.
The visiting trainer password stays in the language of the Easy Chat menu.

The Match Call text area has 184 dots per line after reserving the portrait
and prompt. Birch's ratings fit that area as well as the field message box.
Each of the 78 contact profiles has four lines of 126 dots in the narrow font.
The wave also keeps 1,057 strings (1,202 words) as written, outside the translated
totals above. These are opponent and trade names, species in Mechadoll
answers, keyboard letters and the 113 credits lines that are people's or
organizations' names (240 words).

Wave 4 is complete: every string of the inventory is translated or kept on
purpose (170,504 of 170,504 source words). The three Union Room messages
that animate repeated dots remain as pret wrote them.

The last part (2026-12-16) covers the TV shows (the drafts of the first TV
pass plus the rest of `data/text/tv.inc`), the apprentices, every Battle
Frontier facility, decorations, the credits and the Easy Chat words. Frontier,
TV and apprentice text is in `data/maps/*` and `data/text/*.inc`, so it needs
no patch. Patches 0164 and 0165 give the decoration, credits and Easy Chat
headers their overlay tables. Decoration names are 15 characters at most in
the narrow font (`BON. CYNDAQUIL` and five more doll names abbreviate
BONECO); the apprentices' `sensei` is epicene on purpose. The Easy Chat
picker lists words in the English order its pret tables compile in
(`alphabeticalOrder` and `gEasyChatWordsByLetter_*`) with the catalog alone;
patch 0262 orders them by the Portuguese text (section 10, "The Easy Chat
picker's order"). Native-speaker review is still pending.

Work that is not text:
- the art with English words (section 10): type chips, `Lv`/`HP`/`EXP`, the summary's pane headers, the
  trainer card, the Pokédex's tabs, the title screen. They need localized graphics;
- fit profiles for the 1,525 strings that have none;
- the berries' bare names (`CHERI`) stay as listed in the glossary.
- the naming screen has no `ã`/`õ` keys by the owner's decision, so a nickname cannot spell them.

## 10. Code that differs by language

Patch 0151 puts every language-specific branch in 0112–0118 behind
`PortLanguageIsPtBr()` in `include/platform/language.h`. It reads the same
`PORT_SETTING_LANGUAGE` as the text lookup and the port page.

| Patch | What it changes in Portuguese | Why the catalog could not do it |
|---|---|---|
| 0112 | `ZIGZAGOON selvagem usou…`, `MUDKIP inimigo` | the code puts "Wild "/"Foe " before the name |
| 0113 | `ATAQUE de MUDKIP aumentou muito!` | the code buffers adverb then verb |
| 0114 | `POKéMON SEMENTE` | the code joins the category and "POKéMON" in English order |
| 0115 | `1,7 m`, `6,9 kg` in the Pokédex | the page converts the data to feet and pounds |
| 0116 | `FRUTAS CHERI` | the code writes "<name> BERRIES" |
| 0117 | a berry's size in `cm` | the tag screen converts to inches |
| 0118 | `Apelido de WURMPLE?` | the nickname screen prints the species before the title |
| 0155 | The Sootopolis size records show `50,0 cm` for a default LOTAD or SEEDOT | `FormatMonSizeRecord` converts to inches in English. The saved hash and size comparisons are independent of language. |
| 0159 | The Berry Blender shows `FRUTA CHERI` | The results screen appends the English suffix to an international name received over the link. The packet and save layouts stay the same. |
| 0262 | The Easy Chat picker lists words, by letter and by group, in the order of their Portuguese text | pret files each word under its English initial in compiled tables; see below |

`tests/dist/catalog.py` initializes both records in memory and checks their
linked game readers in each build, switching languages without reinitializing
the records (`19.6` → `50,0` → `19.6`). It also checks the results formatter through
`CHERI BERRY` → `FRUTA CHERI` → `CHERI BERRY`.

What the catalog solved alone: `MOCHILA` in the battle menu is 2 dots too wide
for its column, so it is printed in the narrow font
(`{FONT_NARROW}MOCHILA{RESET_FONT}`, `% placeholders=any` in the record);
nothing moves and the cursor keeps its place. The summary's labels that sit in
5-tile windows (`AT.ESP.`, `DF.ESP.`, `VELOC.`) are shortened by hand.

Text that stays English because it is a picture, not text: the type chips (`WATER`),
the `Lv`, `HP` and `EXP` tags of the HUD and the summary, the summary's pane
headers (`PROFILE`, `ABILITY`, `TRAINER MEMO`, `ITEM`, `RIBBON`, `STATS`, `EXP.`,
`MOVES`, `DESCRIPTION`), the bag's `MONEY` label, the trainer card, the
Pokédex's `SEEN`/`OWN`/`AREA`/`CRY`/`SIZE`, the title screen. They are art:
a later task draws them, as patch 0110 drew the glyphs.

### The Easy Chat picker's order

pret builds the picker's alphabetical mode from `gEasyChatWordsByLetterPointers`
(`src/data/easy_chat/easy_chat_words_by_letter.h`): 27 lists (Others, A to Z) of
word IDs, filed by the English initial and sorted by the English text. The keys
on the keyboard are those 27 lists. In group mode each group lists its words in
the order of the `alphabeticalOrder` field of its table, the English order, and
the Pokémon and move groups in the order of their value lists. The catalog
translates the words' text but not these tables, so in Portuguese a word sat
under its English initial and a group was out of order.

Patch 0262 fixes that at run time, when the picker opens (`SetUnlockedWordsByAlphabet`
and `SetSelectedWordGroup` in `src/easy_chat.c`, native build only):

- In English nothing runs: the picker lists pret's tables, as before.
- In Portuguese the alphabetical lists the English tables build (unlocked
  words, a species' two entries merged into one, as pret does) are sorted again by
  the text `PortText()` gives each word, then each word goes under its own
  initial. A stable merge sort compares the texts character by character after
  folding: case is ignored, every accented vowel sorts as its base letter (`À Á Â Ã`
  as A, `É Ê` as E, `Í` as I, `Ó Ô Õ` as O, `Ú` as U), `Ç` as C, `Ñ` as N,
  `{PK}` and `{POKEBLOCK}` as P;
  a space sorts before other punctuation, and that before digits and letters, so
  `A ELA` comes before `ABAIXO` as `A LITTLE` does before `ABOUT`; a shorter text
  comes before its extensions; equal texts keep the English order. A text that does not
  start with a letter (`…`, `!`, `?`, `- - -`) goes under Others.
- In group mode the words of every group but the two Pokémon groups are sorted the
  same way after pret builds the list. The Pokémon groups keep pret's order because
  species names are not translated. The moves are translated, so the moves'
  groups follow the Portuguese names.
- Words are stored as IDs (`group << 9 | index`), and only the order the picker
  lists changes: the save, a phrase already written and the other language's
  picker are the same. Nothing is kept in a table: switching LANGUAGE needs no
  rebuild, the lists are made from the overlay each time the picker opens
  (1,708 words at most, two 8 KB sort buffers).

With every group unlocked, 953 of the 1,708 words sit under another letter in
Portuguese. The longest list is C with 156 words (270 fit). `tools/translation/easychat_order.py`
reads pret's tables and the catalog and orders them with Python's Unicode rules,
so it checks the folding table in C independently; `tests/easychat-sort/run.sh`
compares its lists with the IDs the game writes when `ESMERALDA_EASYCHAT_DUMP` is
set (every letter and every group), in both languages and with no settings file, and
checks that a word chosen in the picker is saved with the same ID under both orders.
`tools/evidence/easychat-sort.sh` regenerates `docs/evidence/easychat-sort/` (the
picker in both languages, the order's letter counts and the lists).

## 11. The routes in Portuguese

The route waits on game state. Each V-Blank advances the RNG, so changing the
number of frames spent printing text can change the battle outcomes. On the
integrated catalog the first-gym replay passed at frame 185,763 in Portuguese
and 191,029 in English. The Portuguese menus replay passed at 93,087.
During catalog work the menus route's RUN loop failed (the lead fainted while the route kept trying to escape and the replay
pressed A on a party menu that had no one left), and a one-word change in the mart clerk's greeting
(`Pois não.` to `Claro.`) made it pass again. Neither word is better. If a catalog change makes
`menus.replay` fail, look at its RUN loop first; try an equivalent wording earlier in the route
before suspecting a translation. `tests/translation/run.sh` plays both routes and `wave2.replay`
(`tests/translation/wave2.sh`: the first-gym route with extra screenshots of the story text, waits and
screenshots only) after the slice.

With `ESMERALDA_ROM` set, `tests/translation/run.sh build/dev` selects
Portuguese via a temporary settings file and traces English on the same
executable if gdb is available. An optional second directory containing
a prior static PT-BR executable compares logs and every PNG on all four
replays. Use the same catalog and game patches in that reference.
`tests/settings/run.sh` also switches both ways with the menu, compares
the original English page after switching back, and checks that restarting
in Portuguese draws the same page as switching live.
