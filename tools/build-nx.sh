#!/usr/bin/env bash
# Build the game as a Switch NRO: build/nx-game/esmeraldanx.nro.
#
# 1. On the host: copy pret and apply patches/ (tools/apply_patches.sh), then
#    build pret's tools and assets with pret's own rules. They are data and
#    generated headers, the same for any target.
# 2. In the pinned devkitA64 image (tools/dk.sh): cross-compile pret's C, the
#    data and the platform for aarch64 and link a PIE NRO.
#
# ESMERALDA_LANG=pt-BR tools/build-nx.sh builds the translated game (the catalog
# translations/pt-BR/ written into the build copy, docs/TRANSLATION.md) in
# build/nx-game-pt-BR; the default is English in build/nx-game.
#
# usage: tools/build-nx.sh [ninja args...]
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
LANG_CODE="${ESMERALDA_LANG:-en}"
B=build/nx-game
[[ "$LANG_CODE" == en ]] || B="build/nx-game-$LANG_CODE"
REV="$(git -C "$ROOT" rev-parse --short=10 HEAD 2>/dev/null || echo unknown)"
if ! git -C "$ROOT" diff --quiet HEAD -- platform cmake patches CMakeLists.txt tools 2>/dev/null; then REV="$REV-dirty"; fi

"$ROOT/tools/apply_patches.sh" --lang "$LANG_CODE" "$ROOT/$B/pret"
make -C "$ROOT/$B/pret" -f "$ROOT/tools/pret_assets.mk" -j"$(nproc)" native-assets

"$ROOT/tools/dk.sh" cmake -S . -B "$B/cmake" -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=/opt/devkitpro/cmake/Switch.cmake \
  -DCMAKE_BUILD_TYPE=Release -DPRET_DIR="/src/$B/pret" -DPRET_APPLY_PATCHES=OFF \
  -DNX_GIT_REV="$REV" >/dev/null
"$ROOT/tools/dk.sh" cmake --build "$B/cmake" -- "$@"
cp "$ROOT/$B/cmake/esmeraldanx.nro" "$ROOT/$B/esmeraldanx.nro"
ls -l "$ROOT/$B/esmeraldanx.nro"
sha1sum "$ROOT/$B/esmeraldanx.nro"
