#!/usr/bin/env bash
# Regenerates platform/save_layout/save_layout_gen.{c,h} and save_layout_report.md
# from the DWARF of pret's headers, compiled for the GBA (pret's modern flags,
# devkitARM) and natively (host gcc for x86-64, devkitA64 for aarch64).
# Usage: tools/save-layout/gen.sh          regenerate in place
#        tools/save-layout/gen.sh --check  fail if the committed output is stale
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
PRET=$ROOT/third_party/pokeemerald
B=$ROOT/build/save-layout
OUT=$ROOT/platform/save_layout
DEVKITARM=devkitpro/devkitarm@sha256:116afba8df8453961de2936ffab20dd441edf4d682856c1ec8b0e53d7ed0bbf5
DEVKITA64=devkitpro/devkita64@sha256:1fc388c3a0d34bd2045a6dadcb1020e069d5f876a187fd705de14b4440c00282
# pret's Makefile, MODERN=1: CPPFLAGS and CFLAGS, plus -g.
GBA_FLAGS="-Wno-trigraphs -DMODERN=1 -mthumb -mthumb-interwork -O2 -mabi=apcs-gnu -mtune=arm7tdmi -march=armv4t -fno-toplevel-reorder -Wno-pointer-to-int-cast -g"
NATIVE_FLAGS="-DMODERN=1 -O2 -g"
A64_FLAGS="-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE"

[ -f "$PRET/Makefile" ] || { echo "gen.sh: run 'git submodule update --init' first" >&2; exit 1; }
python3 -c 'import elftools' 2>/dev/null || { echo "gen.sh: needs pyelftools (pip install --user pyelftools)" >&2; exit 1; }

mkdir -p "$B/include/constants" "$B/mapjson-out"
# pret generates map_groups.h and layouts.h at build time; build mapjson to get them.
if [ ! -x "$B/mapjson" ]; then
    g++ -std=c++11 -O2 "$PRET/tools/mapjson/json11.cpp" "$PRET/tools/mapjson/mapjson.cpp" -o "$B/mapjson"
fi
"$B/mapjson" groups emerald "$PRET/data/maps/map_groups.json" "$B/mapjson-out" "$B/include/constants" >/dev/null
"$B/mapjson" layouts emerald "$PRET/data/layouts/layouts.json" "$B/mapjson-out" "$B/include/constants" >/dev/null

python3 "$ROOT/tools/save-layout/save_layout.py" extract "$PRET" "$B/include"
python3 "$ROOT/tools/save-layout/save_layout.py" probe "$B/probe.c"
INC="-iquote $PRET/include -iquote $B/include -iquote $B/include/constants"

docker run --rm -v "$ROOT:$ROOT" -w "$B" "$DEVKITARM" \
    /opt/devkitpro/devkitARM/bin/arm-none-eabi-gcc -c $INC $GBA_FLAGS probe.c -o probe-gba.o
gcc -c $INC $NATIVE_FLAGS "$B/probe.c" -o "$B/probe-x86-64.o"
docker run --rm -v "$ROOT:$ROOT" -w "$B" "$DEVKITA64" \
    /opt/devkitpro/devkitA64/bin/aarch64-none-elf-gcc -c $INC $NATIVE_FLAGS $A64_FLAGS probe.c -o probe-aarch64.o

DEST=$OUT
if [ "${1:-}" = "--check" ]; then
    DEST=$B/check
fi
mkdir -p "$DEST"
python3 "$ROOT/tools/save-layout/save_layout.py" gen "$B/probe-gba.o" \
    --native "x86-64=$B/probe-x86-64.o" --native "aarch64=$B/probe-aarch64.o" "$DEST"

if [ "$DEST" != "$OUT" ]; then
    for f in save_layout_gen.h save_layout_gen.c save_layout_report.md; do
        diff -u "$OUT/$f" "$DEST/$f" || { echo "gen.sh --check: $f is stale; run tools/save-layout/gen.sh" >&2; exit 1; }
    done
    echo "gen.sh --check: generated files are up to date"
fi
