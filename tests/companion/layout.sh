#!/usr/bin/env bash
# The companion page's layout, at every screen shape (docs/COMPANION.md, section 6.1).
#   1. tools/companion/layout-check.mjs on the page of this tree: 28 viewports (the owner's Galaxy S23 Ultra at both
#      of its display sizes, portrait and landscape, with the browser's toolbars shown and hidden, and at Android's
#      largest font size; a small Android phone, two iPhones, a foldable's cover and inner screens, three tablets,
#      a desktop), each tab, in the field and in a battle, English and Portuguese, against the mock game
#      (tools/companion/mock-server.py): no sideways scroll, nothing outside the screen or under a safe area, no text
#      cut off or spilling out of its box, every tap target at least 44 x 44 CSS px, nothing behind the tab bar,
#      every picture of the game at a whole number of device pixels per game pixel.
#   2. the same check on the page of v1.1 (13d607f, before the layout work), for the S23 viewports only. It must FAIL
#      there: a check that passes a page it was written to reject is blind.
# Needs node 22+ and google-chrome (skipped, loudly, without them). A few minutes; one Chrome.
# usage: tests/companion/layout.sh [OUT_DIR]
set -uo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
OUT="$(realpath -m "${1:-$ROOT/build/companion/layout}")"
mkdir -p "$OUT"
if ! command -v node > /dev/null || ! command -v "${CHROME:-google-chrome}" > /dev/null; then
  echo "SKIP layout: needs node 22+ and google-chrome"
  exit 0
fi
failed=0
if node "$ROOT/tools/companion/layout-check.mjs" --json "$OUT/layout.json" > "$OUT/layout.log" 2>&1; then
  echo "PASS layout: $(grep '^layout:' "$OUT/layout.log")"
else
  cat "$OUT/layout.log"
  echo "FAIL layout"
  failed=1
fi
if git -C "$ROOT" cat-file -e 13d607f^{commit} 2> /dev/null; then
  if node "$ROOT/tools/companion/layout-check.mjs" --web-rev 13d607f --only s23 --expect-fail > "$OUT/layout-control.log" 2>&1; then
    echo "PASS layout control: the page of v1.1 fails the check ($(grep '^layout:' "$OUT/layout-control.log" | sed 's/^layout: //'))"
  else
    cat "$OUT/layout-control.log"
    echo "FAIL layout control: the check passed the page of v1.1, which it must reject"
    failed=1
  fi
else
  echo "SKIP layout control: the history before the layout work (13d607f) is not in this clone"
fi
exit $failed
