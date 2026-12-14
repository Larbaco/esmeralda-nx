# Translation: Brazilian Portuguese (pt-BR)

Status (2026-12-14, second run): waves 1 to 3 are done: 7,051 strings and
43,300 words, 25% of the text (the slice's 394 strings are inside them). Eight
patches (0111 to 0118) make the code say natural Portuguese behind one predicate
(section 10). Wave 4, 127,000 words, is not started. Nothing here has been read by
a native speaker.

```bash
cmake -S . -B build/ptbr -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DCMAKE_PREFIX_PATH=$HOME/.cache/emeraldrecomp/sdl2-2.32.10 -DESMERALDA_LANG=pt-BR
ninja -C build/ptbr
build/ptbr/esmeralda                                   # the game, in Portuguese
ESMERALDA_LANG=pt-BR tools/build-nx.sh                 # build/nx-game-pt-BR/esmeraldanx.nro (not built in this task)
tests/translation/run.sh build/dev build/ptbr          # the tooling's checks and the slice
```

## Owner's decisions (2026-12-14)

- **Language choice:** a LANGUAGE option in the OPTION menu, with both
  languages in **one NRO**, switched at runtime. This supersedes section 2's
  recommendation of one build per language. It is designed together with
  distribution phase D3 (`docs/DISTRIBUTION.md`): when the game's text is
  read from the player's ROM at runtime, the PT-BR catalog becomes an
  overlay applied at runtime too, so a single NRO carries our catalog and
  never Nintendo's text. Until then the build-time PT-BR build
  (`-DESMERALDA_LANG=pt-BR`) stays the way to play and test the
  translation.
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
bare codes such as `{PLAYER}`) and 1,299 that stay as pret has them (species,
trainer and default names, the keyboard's letters).

| Source kind | strings | words |
|---|---:|---:|
| Map scripts (data/maps/*/scripts.inc) | 4,357 | 77,753 |
| Common scripts (data/scripts, data/event_scripts.s) | 535 | 6,994 |
| Trainer and NPC speech (data/text/trainers.inc, match_call.inc, apprentice.inc) | 1,746 | 31,612 |
| Other data/text/*.inc (intro, TV, contest, tent, berries...) | 1,292 | 19,735 |
| UI strings (src/strings.c) | 1,593 | 4,876 |
| Battle messages (src/battle_message.c, battle_main.c) | 533 | 1,828 |
| Item names and descriptions | 618 | 3,236 |
| Move names and descriptions | 708 | 3,596 |
| Ability, nature and ribbon text | 245 | 603 |
| Pokédex entries and categories | 774 | 10,752 |
| Trainer names and classes (names kept; classes translate) | 968 | 1,002 |
| Easy Chat words | 998 | 1,147 |
| Match Call, union room, trade, credits, decorations | 944 | 4,517 |
| Place names (region_map_sections.json) | 212 | 426 |
| Hard-coded strings in other src/*.c and src/data/* | 248 | 1,034 |
| **Total** | **15,771** | **169,111** |

For scale, 169,000 words is a long novel's length. 46% of it is in the maps'
scripts, 19% more is trainer, Match Call and apprentice speech.

## 2. Approach

**Recommendation: a build-time catalog. The build copy of pret gets the
catalog's text after the patches, and the result is a separate PT-BR build
(`-DESMERALDA_LANG=pt-BR`, or `ESMERALDA_LANG=pt-BR tools/build-nx.sh` for a
separate NRO).** The English build does not run the step: its pret copy is
pin plus patches, as before.

Why it beats a runtime language switch here:

| | Build-time catalog (chosen) | Runtime switch |
|---|---|---|
| What it needs | one script step; pret's text is replaced in the copy | both string sets in one binary and a pointer indirection at every reader |
| Why that is big | none | `.string` labels are named by bytecode (D1 slot-relative pointers, `msgbox Label`); `gMoveNames[]`, `gItems[].name`, `gTypeNames[]` are arrays of fixed-size arrays, not pointers; each reader (`ShowFieldMessage`, the bag, battle strings, 20 more) would take a language, and each table would be two tables |
| Replay and route gates | English unchanged: same bytes, same logs. The PT-BR build plays the same replays (they wait on game state), but its log cannot equal the English evidence (below) | a switch in every pointer read; each gate would have to be rerun for the switch itself, and the D1 `-Werror` casts re-audited |
| `--narrow` and mGBA comparisons | English only, as today: the PT-BR text has no oracle; mGBA runs the owner's English ROM | same, plus the risk that the indirection changes an English pixel |
| Saves | identical layout (rule 5). Text in a save is only what the player typed; the new glyphs (below) show as a blank gap in mGBA | the same |
| A language option in the OPTION menu | not as a runtime setting. Option: the port's settings file names the language and, at boot, the NRO chain-loads the other one (`envSetNextLoad`); two NROs, one setting | native |
| A pret bump | the catalog's `<` lines no longer equal pret's: `apply.py` refuses the stale record and says which | the same, in two places |

The route log differs because the RNG advances once per V-Blank and the
Portuguese text takes other frame counts: `first-gym.replay` in the PT-BR
build logs the same 390 lines, 129 of them with other numbers (HP, battle
turns), and passes at frame 191,459 (English: 191,029). A byte-for-byte
comparison against `docs/evidence/g1/` is an English-build gate.

**Owner's decision points**

1. Build-time with one NRO per language, or the settings option
   (chain-load now, a real runtime switch later). Cost of the switch: most of
   `docs/PATCHES.md` touches again.
2. Terminology. Bulbapedia lists no Brazilian Portuguese for the main series
   (including Scarlet/Violet). Official terms come from the products it
   cites (UNITE, TCG, anime, manga) and from your brief; the rest is ours
   (`translations/pt-BR/glossary.md`, source per term). Say if another source
   should win.
3. Place names: `VILA` for Town, `CIDADE` for City, `ROTA` for Route; proper
   names stay. No official Hoenn names exist in Portuguese.
4. Code changes for language. The slice needed none, at a cost:
   `Selvagem ZIGZAGOON usou…` because the game puts the "Wild "/"Foe " prefix
   before the name in code, stat messages as `ATAQUE muito reduzido!`
   because the code joins an adverb and a verb in English order, `BOLSA` in
   the battle menu because `MOCHILA` is 2 dots too wide for its column. A
   patch could change the order; it would touch `battle_message.c` (battle
   work is on w5). Not done.
5. Names with `ã õ` cannot be typed: the naming screen's keyboard has no
   such keys. Adding keys changes the keyboard layout only in the PT-BR build.
   Not done.
6. A native speaker's review before anything ships.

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
- The applier replaces text in the build copy (`.string` lines are rewritten
  one per `\n \l \p`, `_("...")` in place). It refuses a character the patched
  charmap cannot print and a `{CODE}` the English has and the translation
  lacks. Codes that carry a position or a time (`CLEAR_TO 56`, `PAUSE 32`) are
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
them in step. The English game never prints the codes: `perf-gates.sh` passes
with the patch in the default build.

A name or nickname with one of them shows as a blank gap in mGBA and in an
unpatched build (the codes are blank glyphs there). The save layout does not
change. The keyboard cannot type them yet (decision 5).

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
same profiles (498 translated strings, 0 problems).

## 6. Waves

By what a player sees first. Words, strings in the tree, and how much of each wave the
catalog has (a string kept as pret has it, like a species name, counts as done in
`coverage.py`; the right-hand columns count only text a translator wrote):

| Wave | strings | words | `coverage.py` before / after | translated text, strings / words |
|---|---:|---:|---|---:|
| 1. Intro, menus, battle UI (`strings.c`, `battle_message.c`, the intro, save, nurse, mart, PC, SURF) | 2,246 | 7,391 | 303 str, 1,081 words (15%) / **100%** | 2,184 / 7,285 |
| 2. Littleroot to Rustboro scripts, common scripts, place names, trainers of Routes 102-104 and 116, the PROFILE MAN | 984 | 14,979 | 241 str, 3,234 words (22%) / **100%** | 984 / 14,979 |
| 3. Items, moves, abilities, natures, Pokédex, trainer classes, berries, ribbons | 3,821 | 20,962 | 1,253 str, 1,307 words (6%) / **100%** | 2,581 / 19,672 |
| 4. Everything else: later maps, trainer speech, TV, Match Call, apprentices, contests, Frontier, Easy Chat, credits | 10,019 | 127,172 | 0 / 0 | 0 |

The 12 strings of the PROFILE MAN moved from wave 4 to wave 2 (`waves.txt`): `tests/route/menus.replay`
prints them, so a first-hour player reads them. The record of how wave 3 was written: moves, abilities and
items took Bulbapedia's Brazilian Portuguese term where it exists and fits; the rest are `own`
(`translations/pt-BR/glossary.md` has the families). The Pokédex's 386 entries are re-told in four lines, not
translated word for word, and every length is converted to metric.

`tools/translation/coverage.py` prints this table and the slice row. A wave is done when every string has
a `>` text, fits, and `trace-report.py` finds none of its strings untranslated in a replay of the route
that reaches them: `tests/translation/run.sh` runs that on `first-gym.replay` and `menus.replay` (0 strings
untranslated in the 233 and 320 they print).

**Windows.** 1,306 of the 5,750 catalog strings have no fit profile: the labels and messages of screens that
size themselves (menus, the Battle Frontier, Pokénav, Wonder Cards, the union room), which `fit.py --lint-width`
checks only against the English width. Each has to be sized from pret's window templates, with the
checker's `--english` run as proof the profile is the game's (`translations/fit-profiles.txt`
has the 376 `use`/`var` rules, many sized this run).

## 7. Tools

| Tool | What |
|---|---|
| `extract.py inventory\|dump\|show\|todo\|fill` | the extractor: every string with its key; what to translate; the English lines |
| `apply.py` | the applier (run by `apply_patches.sh --lang`) |
| `fit.py [--english] [--slice]` | the fit checker; exit 1 on a failure |
| `coverage.py` | the share translated per wave and for the slice |
| `glyphs.py write\|check\|show` | the font glyphs of patch 0110 |
| `trace-text.sh`, `trace-report.py` | gdb logs every string a replay prints; the report says which are not in the catalog |
| `tests/translation/run.sh` | all of the above, and the slice in the PT-BR build |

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
- The English build still passes `tools/perf-gates.sh`.
- The PT-BR build plays `tests/route/first-gym.replay` to the Stone Badge
  (PASS, frame 191,459, 390 log lines) and `tests/route/menus.replay` (PASS,
  89,336 frames, 65 screenshots). No replay command reads text, so none
  depends on English; they depend on the number of frames text takes only
  through the RNG.
- `trace-report.py`: of the 85 sources the slice's run prints, 74 are in the
  catalog and 11 are not pret strings (the player's name, numbers, buffers).
  The menus replay's other screens (the bag, the Pokédex, the party) are still
  English: waves 1 and 3.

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

## 9. What remains

Wave 4, 127,172 words in 10,019 strings: trainer speech (31,600 words), the rest of the maps, TV, Match Call,
apprentices, contests, the Frontier, Easy Chat's 998 words, the credits. This run wrote 39,300 words
in one session of one lead and eight workers in parallel (the English count of the strings: the lead 3,400, two
Sonnet workers 3,200, six Opus workers 30,100, plus the first run's 4,000 and the existing text); wave 4 is
three times that, so about three runs of the same shape. A native speaker's review comes first: it changes the style
guide the later work follows.

Work that is not text:
- the art with English words (section 10): type chips, `Lv`/`HP`/`EXP`, the summary's pane headers, the
  trainer card, the Pokédex's tabs, the title screen. They need new graphics in the PT-BR build;
- fit profiles for the 1,306 strings that have none;
- the berries' bare names (`CHERI`) and the Mossdeep scripts that print a Lotad's size in inches
  (`gSpecialVar` in inches) and the Berry Powder/Contest "inches" texts are wave 4's code;
- the naming screen has no `ã`/`õ` keys by the owner's decision, so a nickname cannot spell them.

## 10. Code that differs by language

The owner allowed code patches for natural Portuguese (2026-12-14). Every one is
behind one predicate, `PORT_LANG_PTBR` (`include/platform/language.h`, patch
0111): `0` in the file the patch carries, so each `if (PORT_LANG_PTBR)` folds
away in the English build and its code, data and pixels are pret's
(`tools/perf-gates.sh` passes with the series). `apply.py` rewrites the line to
`1` when it writes the pt-BR catalog. The runtime LANGUAGE option (distribution
phase D3) changes that one definition into a read of the setting; no call site
changes.

| Patch | What it changes in Portuguese | Why the catalog could not do it |
|---|---|---|
| 0112 | `ZIGZAGOON selvagem usou…`, `MUDKIP inimigo` | the code puts "Wild "/"Foe " before the name |
| 0113 | `ATAQUE de MUDKIP aumentou muito!` | the code buffers adverb then verb |
| 0114 | `POKéMON SEMENTE` | the code joins the category and "POKéMON" in English order |
| 0115 | `1,7 m`, `6,9 kg` in the Pokédex | the page converts the data to feet and pounds |
| 0116 | `FRUTAS CHERI` | the code writes "<name> BERRIES" |
| 0117 | a berry's size in `cm` | the tag screen converts to inches |
| 0118 | `Apelido de WURMPLE?` | the nickname screen prints the species before the title |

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

## 11. The routes in the PT-BR build

`tests/route/first-gym.replay` and `menus.replay` wait on game state, never on text, so they play in any
language; but a language takes other frames to print its text and the RNG advances once a frame. In the
PT-BR build the first-gym route passes at another frame (175,663 on this branch, English 191,029) and the
menus route's wild battle takes another path. That path is not always a good one: with the finished catalog
the menus route's RUN loop failed (the lead fainted while the route kept trying to escape and the replay
pressed A on a party menu that had no one left), and a one-word change in the mart clerk's greeting
(`Pois não.` to `Claro.`) made it pass again. Neither word is better. If a catalog change makes
`menus.replay` fail, look at its RUN loop first; try an equivalent wording earlier in the route
before suspecting a translation. `tests/translation/run.sh` plays both routes and `wave2.replay`
(`tests/translation/wave2.sh`: the first-gym route with extra screenshots of the story text, waits and
screenshots only) after the slice.
