#!/usr/bin/env bash
# The three fixes of 2026-12-15 (docs/NEXT.md, "Widescreen fixes"), each on
# the case that showed it, drawn by a build and checked:
#   levelup  tests/route/menus.replay's first level-up: the box (BG1,
#            patch 0091) leaves the battle's left margin as it was the frame
#            before (it showed the box's right border at the frame's left
#            edge); the GBA width is unchanged (--narrow)
#   banner   the same level-up with the banner forced on in gdb
#            (Cmd_drawlvlupbox from state 1, as for a Pokemon that is not
#            sent out): BG2's map is 64 tiles across and does not wrap
#   start    tools/evidence/start_menu.replay in English and Portuguese:
#            the start menu (patch 0162) opens with QUIT GAME at the width it
#            keeps when the cursor moves
#   lz77     the LZ77 header warnings on tests/route/menus.replay (21 before:
#            DecompressTrainerBackPic's zero-size header)
# With BEFORE_BUILD, the same runs of that build go beside them in
# docs/evidence/widescreen-fixes/ (before | after) and its checks are reported
# without failing the run.
#   tools/evidence/widescreen-fixes.sh BUILD_DIR [BEFORE_BUILD]   (needs ESMERALDA_ROM)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD="$(realpath "${1:-$ROOT/build/dev}")"
BEFORE="${2:+$(realpath "$2")}"
OUT="$ROOT/docs/evidence/widescreen-fixes"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
# The menus replay's first level-up box: frame 24437 the message before it,
# 24438 its first page, 24440 its second.
LEVELUP_FRAMES=(24437 24438 24440)

shots() { # shots BUILD DIR: every case's frames into DIR
  local build=$1 dir=$2 args=() f
  mkdir -p "$dir"
  for f in "${LEVELUP_FRAMES[@]}"; do args+=(--shot "$f:$dir/levelup-$f.png"); done
  "$build/esmeralda" --headless --replay "$ROOT/tests/route/menus.replay" --replay-out "$dir/r-wide" \
    --frames 24445 "${args[@]}" > /dev/null 2>&1
  "$build/esmeralda" --headless --replay "$ROOT/tests/route/menus.replay" --replay-out "$dir/r-narrow" \
    --frames 24445 --narrow --shot "24438:$dir/levelup-narrow.png" > /dev/null 2>&1
  printf 'language=pt-BR\n' > "$dir/pt.txt"
  "$build/esmeralda" --headless --replay "$ROOT/tools/evidence/start_menu.replay" --replay-out "$dir/start-en" \
    > /dev/null 2>&1
  "$build/esmeralda" --headless --replay "$ROOT/tools/evidence/start_menu.replay" --replay-out "$dir/start-pt" \
    --settings "$dir/pt.txt" > /dev/null 2>&1
  "$build/esmeralda" --headless --replay "$ROOT/tests/route/menus.replay" --replay-out "$dir/r-full" \
    > /dev/null 2> "$dir/menus-stderr.log"
  if command -v gdb > /dev/null; then
    args=()
    for f in 24437 24446 24452; do args+=(--shot "$f:$dir/banner-$f.png"); done
    cat > "$dir/banner.gdb" <<'EOF_GDB'
set pagination off
break Cmd_drawlvlupbox if gBattleScripting.drawlvlupboxState == 0
commands
silent
set var gBattleScripting.drawlvlupboxState = 1
continue
end
run
EOF_GDB
    gdb -batch -x "$dir/banner.gdb" --args "$build/esmeralda" --headless --replay "$ROOT/tests/route/menus.replay" \
      --replay-out "$dir/r-banner" --frames 24460 "${args[@]}" > /dev/null 2>&1
  fi
}

# check NAME DIR: the build in DIR passes the checks (status), each printed.
check() {
  python3 -I - "$1" "$2" <<'EOF_PY'
import pathlib, sys
from PIL import Image
name, d = sys.argv[1], pathlib.Path(sys.argv[2])
def rgb(p): return Image.open(p).convert("RGB")
results = []
# levelup: the left margin (x 0-21) is the frame before's, the box's two pages.
before = rgb(d / "levelup-24437.png")
for f in (24438, 24440):
    im = rgb(d / f"levelup-{f}.png")
    same = all(im.getpixel((x, y)) == before.getpixel((x, y)) for y in range(160) for x in range(22))
    results.append((f"levelup {f}: the left margin is the frame before's", same))
narrow = rgb(d / "levelup-narrow.png")
results.append(("levelup --narrow: 240 wide", narrow.width == 240))
# start: the window (GBA x 136-239, but for the cursor's x 152-159) is the
# same before and after the cursor moves; the frame's columns are the same
# in both languages.
def cols(path, frame_only):
    im = rgb(path)
    x0 = (im.width - 240) // 2
    keep = [gx for gx in range(136, 240) if not 152 <= gx < (232 if frame_only else 160)]
    return [im.getpixel((x0 + gx, y)) for y in range(160) for gx in keep]
for lang in ("en", "pt"):
    results.append((f"start {lang}: same window before and after the cursor moves",
                    cols(d / f"start-{lang}/start-first.png", False) == cols(d / f"start-{lang}/start-moved.png", False)))
results.append(("start: the same width in English and Portuguese",
                cols(d / "start-en/start-first.png", True) == cols(d / "start-pt/start-first.png", True)))
warnings = sum("LZ77UnCompWram: the header names another format" in l
               for l in open(d / "menus-stderr.log", errors="replace"))
results.append((f"lz77: {warnings} header warning(s) on the menus replay", warnings == 0))
for text, ok in results:
    print(f"{name}: {'PASS' if ok else 'FAIL'} {text}")
sys.exit(0 if all(ok for _, ok in results) else 1)
EOF_PY
}

# sheet OUT BEFORE AFTER: the two side by side (before | after), or AFTER alone.
sheet() {
  python3 -I - "$@" <<'EOF_PY'
import sys
from PIL import Image
out, paths = sys.argv[1], [p for p in sys.argv[2:] if p]
ims = [Image.open(p).convert("RGB") for p in paths]
w = sum(im.width for im in ims) + 4 * (len(ims) - 1)
s = Image.new("RGB", (w, max(im.height for im in ims)), (255, 255, 255))
x = 0
for im in ims:
    s.paste(im, (x, 0))
    x += im.width + 4
s.save(out)
EOF_PY
}

shots "$BUILD" "$WORK/after"
if [[ -n "$BEFORE" ]]; then
  shots "$BEFORE" "$WORK/before"
  check before "$WORK/before" || true
fi
status=0
check after "$WORK/after" || status=1

mkdir -p "$OUT"
rm -f "$OUT"/*.png
b() { [[ -n "$BEFORE" ]] && echo "$WORK/before/$1" || true; }
for f in 24438 24440; do sheet "$OUT/levelup-$f.png" "$(b "levelup-$f.png")" "$WORK/after/levelup-$f.png"; done
cp "$WORK/after/levelup-narrow.png" "$OUT/levelup-narrow-after.png"
for lang in en pt; do
  for s in start-first start-moved; do
    sheet "$OUT/$s-$lang.png" "$(b "start-$lang/$s.png")" "$WORK/after/start-$lang/$s.png"
  done
done
if [[ -e "$WORK/after/banner-24446.png" ]]; then
  sheet "$OUT/banner-after.png" "$WORK/after/banner-24437.png" "$WORK/after/banner-24446.png" \
    "$WORK/after/banner-24452.png"
fi
for kind in before after; do
  [[ -e "$WORK/$kind/menus-stderr.log" ]] || continue
  printf '%s: %s LZ77 header warning(s) on tests/route/menus.replay\n' "$kind" \
    "$(grep -c 'LZ77UnCompWram: the header names another format' "$WORK/$kind/menus-stderr.log" || true)"
done | tee "$OUT/lz77.txt"
exit $status
