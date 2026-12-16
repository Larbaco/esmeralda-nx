#!/usr/bin/env bash
# The Easy Chat picker's word order (patch 0262, docs/TRANSLATION.md "The Easy
# Chat picker's order"), headless. In Portuguese the alphabetical lists and the
# words of each group follow the Portuguese text, ignoring case and accents; in
# English they are pret's. The game writes the word IDs of every list it builds
# (ESMERALDA_EASYCHAT_DUMP) when the picker opens, and
# tools/translation/easychat_order.py computes the same lists from pret's tables
# and the catalog with Python's Unicode rules; they must be equal.
#   en / pt-BR   open.replay in each language, from a fixture of the menus
#                replay's save with every group unlocked (game cleared, all 386
#                Pokemon seen, the National Pokedex): the dump equals the oracle
#   default      no settings file: the same lists as English
#   refiled      Portuguese lists the same 1,708 words as English, under other
#                letters, and the Pokemon groups keep their order
#   save         profile.replay writes the first word of the letter C into the
#                profile and saves: the file holds that word's ID in each
#                language, and English files the Portuguese word's ID under its
#                own letter, so only the order differs
#   evidence     evidence.replay's pictures in both languages differ
# usage: tests/easychat-sort/run.sh [BUILD_DIR] [OUT_DIR]   (needs ESMERALDA_ROM)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD="$(realpath "${1:-$ROOT/build/dev}")"
OUT="${2:-$ROOT/build/easychat-sort}"
HERE="$ROOT/tests/easychat-sort"
PRET="$(sed -n 's/^PRET_DIR:PATH=//p' "$BUILD/CMakeCache.txt" 2>/dev/null)"
[[ -n "$PRET" && -d "$PRET" ]] || PRET="$BUILD/pret"
ORDER="$ROOT/tools/translation/easychat_order.py"
rm -rf "$OUT"
mkdir -p "$OUT"
failed=0

check() { # check NAME COMMAND...
  if "${@:2}"; then echo "PASS $1"; else echo "FAIL $1"; failed=1; fi
}
play() { # play NAME SCRIPT LANGUAGE: the replay passes, its dump in NAME/stderr.log
  mkdir -p "$OUT/$1"
  if [[ -n "$3" ]]; then printf 'language=%s\n' "$3" > "$OUT/$1/settings.txt"; else : > "$OUT/$1/settings.txt"; fi
  ESMERALDA_EASYCHAT_DUMP=1 "$BUILD/esmeralda" --headless --save "$OUT/fixture.sav" --settings "$OUT/$1/settings.txt" \
    --replay "$HERE/$2.replay" --replay-out "$OUT/$1" > "$OUT/$1/stdout.log" 2> "$OUT/$1/stderr.log"
}
order() { python3 -I "$ORDER" "$@"; }
differ() { ! cmp -s "$1" "$2"; }
# The IDs of the lists of a dump, one line each, for comparing two dumps.
lists() { sed -n 's/^easychat: \(letter\|group\) \([0-9]*\):/\1 \2:/p' "$OUT/$1/stderr.log"; }

check "base: tests/route/menus.replay passes" "$BUILD/esmeralda" --headless \
  --replay "$ROOT/tests/route/menus.replay" --replay-out "$OUT/base" > "$OUT/base.log" 2>&1
python3 -I "$ROOT/tests/qol-w3b/fixture.py" "$OUT/base/replay.sav" "$OUT/fixture.sav" \
  flag:FLAG_SYS_GAME_CLEAR flag:FLAG_SYS_NATIONAL_DEX var:VAR_NATIONAL_DEX:770 dex:seen \
  warp:MAP_PETALBURG_CITY_POKEMON_CENTER_1F:11:4

for lang in en pt-BR; do
  shown=English
  [[ $lang == pt-BR ]] && shown=pt-BR
  check "$lang: open.replay passes" play "open-$lang" open "$lang"
  check "$lang: the picker's lists are the catalog's order" order check "$PRET" --lang "$lang" "$OUT/open-$lang/stderr.log"
  check "$lang: boot.log says which text the alphabet follows" grep -q \
    "^easychat: alphabet by the $shown text, 1708 words" "$OUT/open-$lang/stderr.log"
done
check "default: open.replay passes with no settings" play open-default open ""
check "default: the lists are English's" order check "$PRET" --lang en "$OUT/open-default/stderr.log"

check "refiled: the same words in both languages" python3 -I - "$OUT/open-en/stderr.log" "$OUT/open-pt-BR/stderr.log" <<'EOF_PY'
import re, sys

def read(path):
    out = {}
    for line in open(path):
        m = re.match(r"easychat: (letter|group) (\d+):\s*(.*)$", line)
        if m:
            out[(m.group(1), int(m.group(2)))] = m.group(3).split()
    return out

en, pt = read(sys.argv[1]), read(sys.argv[2])
letters = lambda d: [w for i in range(27) for w in d[("letter", i)]]
same_set = sorted(letters(en)) == sorted(letters(pt)) and len(set(letters(pt))) == len(letters(pt))
where = lambda d: {w: i for i in range(27) for w in d[("letter", i)]}
moved = sum(1 for w, i in where(en).items() if where(pt)[w] != i)
groups_same = all(sorted(en[k]) == sorted(pt[k]) for k in en if k[0] == "group")
species_same = all(en[("group", g)] == pt[("group", g)] for g in (0, 21))
print(f"refiled: {len(letters(pt))} words, {moved} under another letter, groups hold the same words: {groups_same}, "
      f"Pokemon groups in the same order: {species_same}")
sys.exit(0 if same_set and groups_same and species_same and moved > 500 else 1)
EOF_PY

for lang in en pt-BR; do
  check "save $lang: profile.replay passes" play "profile-$lang" profile "$lang"
done
check "save: each file holds its language's first word of C, and no other profile word moved" python3 -I - \
  "$ROOT/tools/save-facts.py" "$OUT/fixture.sav" "$OUT/profile-en/replay.sav" "$OUT/profile-pt-BR/replay.sav" \
  "$OUT/open-en/stderr.log" "$OUT/open-pt-BR/stderr.log" <<'EOF_PY'
import re, runpy, struct, sys

layout = runpy.run_path(sys.argv[1])

def profile(path):
    _, blocks = layout["newest_slot"](path)
    return struct.unpack_from("<6H", blocks["SaveBlock1"], 0x2BB0)  # SaveBlock1.easyChatProfile

def first_of_c(path):
    for line in open(path):
        m = re.match(r"easychat: letter 3:\s*(\w+)", line)
        if m:
            return int(m.group(1), 16)

before, en, pt = profile(sys.argv[2]), profile(sys.argv[3]), profile(sys.argv[4])
en_c, pt_c = first_of_c(sys.argv[5]), first_of_c(sys.argv[6])
en_letters = {}
for line in open(sys.argv[5]):
    m = re.match(r"easychat: letter (\d+):\s*(.*)$", line)
    if m:
        for w in m.group(2).split():
            en_letters[int(w, 16)] = int(m.group(1))
print(f"profile before {[hex(w) for w in before]}, English {[hex(w) for w in en]}, Portuguese {[hex(w) for w in pt]}")
print(f"English's first C word {en_c:#x}, Portuguese's {pt_c:#x}, which English files under letter {en_letters[pt_c]}")
ok = en[0] == en_c and pt[0] == pt_c and en[1:] == before[1:] and pt[1:] == before[1:] and en_c != pt_c
ok = ok and en_letters[pt_c] != 3
sys.exit(0 if ok else 1)
EOF_PY

for lang in en pt-BR; do
  check "evidence $lang: evidence.replay passes" play "evidence-$lang" evidence "$lang"
done
for shot in alphabet letter-a letter-c letter-e group-moves; do
  check "evidence: $shot differs between English and Portuguese" differ "$OUT/evidence-en/$shot.png" "$OUT/evidence-pt-BR/$shot.png"
done

if ((failed)); then echo "easychat-sort: FAILED"; exit 1; fi
echo "easychat-sort: ok"
