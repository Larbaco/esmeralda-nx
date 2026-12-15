# QoL W3 item 3, the summary screen (qol_summary_ivs): stats colored by
# nature, A cycling STATS/IVs/EVs on the skills page, the view kept across
# Pokemon, pages and screens, HIDDEN POWER's real type.
# Sourced by run.sh. Rectangles for summary-pixels.py are in GBA frame dots.
PIXELS="$HERE/summary-pixels.py"
SUMMARY_ON='qol_summary_ivs=on\n'
PROMPT=176,0,239,15  # the "A SWITCH" prompt's window
TITLE=0,0,87,15      # the skills page's title tab
NUMBERS_LEFT=128,56,175,103
NUMBERS_RIGHT=216,56,239,103
SP_DEF_ROW=216,72,239,87
SPEED_ROW=216,88,239,103
PICTURE=8,24,71,87   # the Pokemon's picture: it animates, so shots taken at other times differ here
pixels() { python3 -I "$PIXELS" "$@"; }
summary_not() { ! "$@"; }

check "summary: the skills page, OFF" play summary-off summary-skills "$SAVE" ''
check "summary: the skills page, ON" play summary-on summary-skills "$SAVE" "$SUMMARY_ON"
check "summary: the skills page in Portuguese, ON" play summary-pt summary-skills "$SAVE" "${SUMMARY_ON}language=pt-BR\n"
check "summary OFF: no qol line" quiet summary-off
check "summary OFF: A on the skills page does nothing" \
  pixels except "$OUT/summary-off/skills-stats.png" "$OUT/summary-off/skills-a.png" $PICTURE
check "summary ON: A logged the IVs view" logged summary-on 'summary view 1'
check "summary ON: A logged the EVs view" logged summary-on 'summary view 2'
check "summary ON: A logged the STATS view" logged summary-on 'summary view 0'

# The stats view: only the prompt and the numbers differ, the nature's colors
# are there, and the original has none.
check "summary: stats view ON differs from OFF only in the prompt and the numbers" \
  pixels only "$OUT/summary-off/skills-stats.png" "$OUT/summary-on/skills-stats.png" $PROMPT $NUMBERS_LEFT $NUMBERS_RIGHT
check "summary: the prompt shows" pixels differs "$OUT/summary-off/skills-stats.png" "$OUT/summary-on/skills-stats.png" $PROMPT
check "summary: Gentle nature, SP. DEF red" pixels color "$OUT/summary-on/skills-stats.png" red $SP_DEF_ROW
check "summary: SPEED under it is not" summary_not pixels color "$OUT/summary-on/skills-stats.png" red $SPEED_ROW
check "summary: Gentle nature, DEFENSE blue" pixels color "$OUT/summary-on/skills-stats.png" blue $NUMBERS_LEFT
check "summary OFF: no red numbers" summary_not pixels color "$OUT/summary-off/skills-stats.png" red $NUMBERS_LEFT $NUMBERS_RIGHT
check "summary OFF: no blue numbers" summary_not pixels color "$OUT/summary-off/skills-stats.png" blue $NUMBERS_LEFT $NUMBERS_RIGHT
check "summary: a Pokemon with a neutral nature has no colors" \
  summary_not pixels color "$OUT/summary-on/skills-second.png" red $NUMBERS_LEFT $NUMBERS_RIGHT

# The IVs and EVs views name themselves in the title tab and change the numbers.
check "summary: IVs view differs from the stats view only in the title and the numbers" \
  pixels only "$OUT/summary-on/skills-stats.png" "$OUT/summary-on/skills-a.png" $TITLE $NUMBERS_LEFT $NUMBERS_RIGHT $PICTURE
check "summary: EVs view differs from the IVs view only in the title and the numbers" \
  pixels only "$OUT/summary-on/skills-a.png" "$OUT/summary-on/skills-evs.png" $TITLE $NUMBERS_LEFT $NUMBERS_RIGHT $PICTURE
check "summary: the IVs view's title tab differs from the stats view's" \
  pixels differs "$OUT/summary-on/skills-stats.png" "$OUT/summary-on/skills-a.png" $TITLE
check "summary: the EVs view's title tab differs from the IVs view's" \
  pixels differs "$OUT/summary-on/skills-a.png" "$OUT/summary-on/skills-evs.png" $TITLE
check "summary: in Portuguese the IVs view's title tab differs from the stats view's" \
  pixels differs "$OUT/summary-pt/skills-stats.png" "$OUT/summary-pt/skills-a.png" $TITLE
check "summary: the IVs title is in Portuguese" \
  pixels differs "$OUT/summary-on/skills-a.png" "$OUT/summary-pt/skills-a.png" $TITLE
check "summary: a third A is the stats view again" \
  pixels except "$OUT/summary-on/skills-stats.png" "$OUT/summary-on/skills-stats-again.png" $PICTURE
# The view is kept: across pages, across Pokemon (the same view, pressed or kept).
check "summary: leaving the page and coming back keeps the IVs view" \
  pixels except "$OUT/summary-on/skills-a.png" "$OUT/summary-on/skills-back.png" $PICTURE
check "summary: the next Pokemon keeps the IVs view, as pressing A there makes it" \
  pixels except "$OUT/summary-on/skills-second-kept.png" "$OUT/summary-on/skills-second-ivs.png" $PICTURE
check "summary: the kept IVs view is not the stats view" \
  pixels differs "$OUT/summary-on/skills-second.png" "$OUT/summary-on/skills-second-kept.png" $NUMBERS_LEFT
check "summary: the kept IVs view keeps the IVs title tab" \
  pixels same "$OUT/summary-on/skills-a.png" "$OUT/summary-on/skills-second-kept.png" $TITLE
check "summary: the moves page and back keeps the IVs view on the second Pokemon" \
  pixels except "$OUT/summary-on/skills-second-ivs.png" "$OUT/summary-on/skills-second-again.png" $PICTURE
check "summary: and the one before it, too" \
  pixels except "$OUT/summary-on/skills-a.png" "$OUT/summary-on/skills-first-again.png" $PICTURE
check "summary OFF: the next Pokemon and the one before are the original" \
  pixels except "$OUT/summary-off/skills-second.png" "$OUT/summary-off/skills-second-again.png" $PICTURE
check "summary OFF: and the first again" \
  pixels except "$OUT/summary-off/skills-stats.png" "$OUT/summary-off/skills-first-again.png" $PICTURE

# The view survives the screen: IVs, DOWN and UP, EVs, pages, B to the party menu,
# the summary again, the view still there (summary-keep.replay asserts it).
check "summary: the view across Pokemon, pages and screens, ON" play summary-keep summary-keep "$SAVE" "$SUMMARY_ON"
check "summary keep: logged for another Pokemon" logged summary-keep 'summary kept view 1 for another Pokemon'
check "summary keep: logged on the skills page" logged summary-keep 'summary kept view 2 on the skills page'
check "summary keep: logged the screen opening on the EVs view" logged summary-keep 'summary opens on view 2'
check "summary keep: the IVs view of the second Pokemon is kept, not pressed" \
  pixels same "$OUT/summary-keep/iv-first.png" "$OUT/summary-keep/iv-second.png" $TITLE
check "summary keep: the second Pokemon's numbers are its own" \
  pixels differs "$OUT/summary-keep/iv-first.png" "$OUT/summary-keep/iv-second.png" $NUMBERS_LEFT
check "summary keep: UP brings back the first Pokemon's IVs" \
  pixels except "$OUT/summary-keep/iv-first.png" "$OUT/summary-keep/iv-first-again.png" $PICTURE
check "summary keep: the EVs of the second Pokemon are kept" \
  pixels same "$OUT/summary-keep/ev-first.png" "$OUT/summary-keep/ev-second.png" $TITLE
check "summary keep: the moves page and back keeps the EVs" \
  pixels except "$OUT/summary-keep/ev-first.png" "$OUT/summary-keep/ev-first-back.png" $PICTURE
check "summary keep: the next screen opens on the EVs view" \
  pixels except "$OUT/summary-keep/ev-first.png" "$OUT/summary-keep/ev-reopened.png" $PICTURE
check "summary keep: pressing A from the kept EVs is the stats view" \
  pixels differs "$OUT/summary-keep/ev-reopened.png" "$OUT/summary-keep/stats-after.png" $NUMBERS_LEFT
check "summary keep: and the title tab is the original one" \
  pixels differs "$OUT/summary-keep/ev-reopened.png" "$OUT/summary-keep/stats-after.png" $TITLE

# The other pages are the original: ON leaves nothing of the skills page's prompt.
check "summary: the info page is the same, ON and OFF" same "$OUT/summary-off/info.png" "$OUT/summary-on/info.png"
check "summary: the info page after the skills page is the same" \
  pixels except "$OUT/summary-off/info.png" "$OUT/summary-on/info-after.png" $PICTURE
check "summary: the moves page is the same, ON and OFF" \
  pixels except "$OUT/summary-off/moves.png" "$OUT/summary-on/moves.png" $PICTURE

# HIDDEN POWER: taught from the bag (TM10) to Mudkip, whose IVs make it STEEL.
fixture tm10 --item TM10:1
check "summary: HIDDEN POWER taught from the bag, OFF" play summary-hp-off summary-hp "$OUT/tm10.sav" ''
check "summary: HIDDEN POWER taught from the bag, ON" play summary-hp-on summary-hp "$OUT/tm10.sav" "$SUMMARY_ON"
check "summary HP OFF: no qol line" quiet summary-hp-off
check "summary HP ON: type 8 (STEEL) logged" logged summary-hp-on 'summary hidden power type 8'
check "summary HP: the new move's icon changes, and only the icon" \
  pixels only "$OUT/summary-hp-off/select-move.png" "$OUT/summary-hp-on/select-move.png" 85,96,116,111
check "summary HP: the moves page's icon changes, and only the icon" \
  pixels only "$OUT/summary-hp-off/moves.png" "$OUT/summary-hp-on/moves.png" 85,32,116,47

# Key mashing (summary-mash.py): every key at any moment of the screen, closing
# and opening it between bursts, with the toggle ON. A hang or a crash fails
# the run (its closing `press B until` times out), and the log has the lines
# of the kept view.
mash() { # mash NAME SEED BURSTS SETTINGS
  mkdir -p "$OUT/$1"
  printf '%b' "$4" > "$OUT/$1/settings.txt"
  python3 -I "$HERE/summary-mash.py" "$2" "$3" > "$OUT/$1/mash.replay"
  "$BUILD/esmeralda" --headless --save "$SAVE" --settings "$OUT/$1/settings.txt" \
    --replay "$OUT/$1/mash.replay" --replay-out "$OUT/$1" > "$OUT/$1/stdout.log" 2> "$OUT/$1/stderr.log"
}
check "summary: mashed keys, ON, English (seed 1)" mash summary-mash-en 1 8 "$SUMMARY_ON"
check "summary: mashed keys, ON, Portuguese (seed 2)" mash summary-mash-pt 2 8 "${SUMMARY_ON}language=pt-BR\n"
check "summary mash: the view was kept for another Pokemon" logged summary-mash-en 'summary kept view'
check "summary mash: the screen opened on a kept view" logged summary-mash-pt 'summary opens on view [12]'
