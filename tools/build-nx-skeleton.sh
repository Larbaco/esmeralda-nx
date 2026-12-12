#!/usr/bin/env bash
# Build platform/switch/skeleton into build/nx-skeleton/esmeralda-nx-skeleton.nro
# inside the pinned devkitA64 image (tools/dk.sh).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
REV="$(git -C "$ROOT" rev-parse --short=10 HEAD 2>/dev/null || echo unknown)"
if ! git -C "$ROOT" diff --quiet HEAD -- platform cmake 2>/dev/null; then REV="$REV-dirty"; fi
"$ROOT/tools/dk.sh" cmake -S platform/switch/skeleton -B build/nx-skeleton -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=/opt/devkitpro/cmake/Switch.cmake \
  -DCMAKE_BUILD_TYPE=Release -DNX_GIT_REV="$REV" >/dev/null
"$ROOT/tools/dk.sh" cmake --build build/nx-skeleton
ls -l "$ROOT/build/nx-skeleton/esmeralda-nx-skeleton.nro"
