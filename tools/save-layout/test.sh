#!/usr/bin/env bash
# Tests the save layout converter.
#  1. offsetof in each compiler (GBA, x86-64, aarch64) agrees with the DWARF
#     walk for every byte-aligned leaf, and the GBA layout agrees with pret's
#     offset comments for the retail save (compile-time asserts).
#  2. The x86-64 round-trip and field tests (platform/save_layout/save_layout_test.c),
#     plus any retail .sav files given as arguments.
# Usage: tools/save-layout/test.sh [retail.sav ...]
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
PRET=$ROOT/third_party/pokeemerald
B=$ROOT/build/save-layout
DEVKITARM=devkitpro/devkitarm@sha256:116afba8df8453961de2936ffab20dd441edf4d682856c1ec8b0e53d7ed0bbf5
DEVKITA64=devkitpro/devkita64@sha256:1fc388c3a0d34bd2045a6dadcb1020e069d5f876a187fd705de14b4440c00282
INC="-iquote $PRET/include -iquote $B/include -iquote $B/include/constants"

# Also checks the committed output is current and leaves the probe objects in $B.
"$ROOT/tools/save-layout/gen.sh" --check

python3 "$ROOT/tools/save-layout/save_layout.py" asserts "$PRET" "$B/probe-gba.o" \
    --native "x86-64=$B/probe-x86-64.o" --native "aarch64=$B/probe-aarch64.o" "$B/asserts.c"
docker run --rm -v "$ROOT:$ROOT" -w "$B" "$DEVKITARM" /opt/devkitpro/devkitARM/bin/arm-none-eabi-gcc \
    -fsyntax-only $INC -Wno-trigraphs -DMODERN=1 -mthumb -mthumb-interwork -mabi=apcs-gnu -march=armv4t asserts.c
echo "asserts: GBA ok"
gcc -fsyntax-only $INC -DMODERN=1 "$B/asserts.c"
echo "asserts: x86-64 ok"
docker run --rm -v "$ROOT:$ROOT" -w "$B" "$DEVKITA64" /opt/devkitpro/devkitA64/bin/aarch64-none-elf-gcc \
    -fsyntax-only $INC -DMODERN=1 asserts.c
echo "asserts: aarch64 ok"

gcc -std=gnu11 -O1 -g -Wall -Wno-unused-function -DMODERN=1 $INC -iquote "$ROOT/platform/save_layout" -iquote "$B" \
    "$ROOT/platform/save_layout/save_layout_test.c" "$ROOT/platform/save_layout/save_layout_gen.c" \
    -o "$B/save_layout_test"
"$B/save_layout_test" "$@"
