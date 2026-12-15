#!/usr/bin/env bash
# Build the game as a Switch NRO: build/nx-game/esmeraldanx.nro.
#
# 1. On the host: copy pret and apply patches/ (tools/apply_patches.sh), then
#    build pret's tools and assets with pret's own rules. They are data and
#    generated headers, the same for any target.
# 2. In the pinned devkitA64 image (tools/dk.sh): cross-compile pret's C, the
#    data and the platform for aarch64 and link a PIE NRO.
#
# Both languages are in one NRO (language=en or pt-BR in settings.txt).
# usage: tools/build-nx.sh [ninja args...]
#   NX_APP_VERSION=0.1.0-preview.1 sets the version hbmenu shows (default 0.1.0).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
B=build/nx-game
REV="$(git -C "$ROOT" rev-parse --short=10 HEAD 2>/dev/null || echo unknown)"
if ! git -C "$ROOT" diff --quiet HEAD -- platform cmake patches CMakeLists.txt tools translations 2>/dev/null; then REV="$REV-dirty"; fi

"$ROOT/tools/apply_patches.sh" "$ROOT/$B/pret"
make -C "$ROOT/$B/pret" -f "$ROOT/tools/pret_assets.mk" -j"$(nproc)" native-assets

"$ROOT/tools/dk.sh" cmake -S . -B "$B/cmake" -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=/opt/devkitpro/cmake/Switch.cmake \
  -DCMAKE_BUILD_TYPE=Release -DPRET_DIR="/src/$B/pret" -DPRET_APPLY_PATCHES=OFF \
  -DNX_GIT_REV="$REV" -DNX_APP_VERSION="${NX_APP_VERSION:-0.1.0}" >/dev/null
"$ROOT/tools/dk.sh" cmake --build "$B/cmake" -- "$@"
cp "$ROOT/$B/cmake/esmeraldanx.nro" "$ROOT/$B/esmeraldanx.nro"
ls -l "$ROOT/$B/esmeraldanx.nro"
sha1sum "$ROOT/$B/esmeraldanx.nro"
