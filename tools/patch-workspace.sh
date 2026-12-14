#!/usr/bin/env bash
# The patch workspace: a git checkout of pret at the pin with patches/ applied
# as commits, for editing patches. Build against it with
#   cmake -B build/dev -DPRET_DIR=$PWD/work/pret -DPRET_APPLY_PATCHES=OFF
# and turn the commits back into patches/ with --export.
#
# Usage:
#   tools/patch-workspace.sh           # create work/pret (refuses if it exists)
#   tools/patch-workspace.sh --export  # work/pret commits -> patches/*.patch
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
WS="${ROOT}/work/pret"
PIN="$(awk 'NF && $1 !~ /^#/ { print $1; exit }' "${ROOT}/patches/PRET_PIN")"

case "${1:-}" in
  "")
    [[ ! -e "$WS" ]] || { echo "error: $WS exists" >&2; exit 1; }
    git clone -q --shared "${ROOT}/third_party/pokeemerald" "$WS"
    git -C "$WS" checkout -q -b native "$PIN"
    shopt -s nullglob
    patches=("${ROOT}"/patches/*.patch)
    if ((${#patches[@]})); then
      git -C "$WS" am -q --committer-date-is-author-date "${patches[@]}"
    fi
    # Only this editable checkout needs a local ignore. The build copy
    # sync must still see generated includes when the catalog changes.
    echo '/include/platform/ptbr*.inc' >> "$WS/.git/info/exclude"
    echo "OK: $WS at $(git -C "$WS" log --oneline -1)"
    ;;
  --export)
    [[ -z "$(git -C "$WS" status --porcelain --untracked-files=no)" ]] \
      || { echo "error: $WS has uncommitted changes" >&2; exit 1; }
    rm -f "${ROOT}"/patches/*.patch
    git -C "$WS" format-patch -q --no-signature --zero-commit --no-numbered \
      --output-directory "${ROOT}/patches" "${PIN}..HEAD"
    ls "${ROOT}/patches"
    ;;
  *) echo "usage: $0 [--export]" >&2; exit 2 ;;
esac
