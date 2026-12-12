#!/bin/sh
# Builds libmgba (static, no frontends, no optional deps) and mgba_frames
# against it. Nothing is installed; both land under $MGBA_DIR and $OUT_DIR.
#
#   MGBA_DIR  holds the mGBA source in src/ (default ~/.cache/esmeralda-nx/mgba);
#             libmgba is built in $MGBA_DIR/build.
#   OUT_DIR   where mgba_frames goes (default ~/.cache/esmeralda-nx/oracle).
#
# COLOR_16_BIT must match between libmgba and the tool: it makes mGBA's
# renderer output raw BGR555 (blends and fades computed on 5-bit channels,
# like the hardware) instead of 8-bit colour.
set -eu

MGBA_DIR=${MGBA_DIR:-$HOME/.cache/esmeralda-nx/mgba}
OUT_DIR=${OUT_DIR:-$HOME/.cache/esmeralda-nx/oracle}
HERE=$(cd "$(dirname "$0")" && pwd)

cmake -S "$MGBA_DIR/src" -B "$MGBA_DIR/build" -G Ninja -Wno-deprecated \
    -DCMAKE_BUILD_TYPE=Release -DLIBMGBA_ONLY=ON \
    -DM_CORE_GBA=ON -DM_CORE_GB=OFF \
    -DUSE_DEBUGGERS=OFF -DUSE_GDB_STUB=OFF -DENABLE_SCRIPTING=OFF -DBUILD_LTO=OFF \
    -DCMAKE_C_FLAGS=-DCOLOR_16_BIT >/dev/null
ninja -C "$MGBA_DIR/build" mgba

mkdir -p "$OUT_DIR"
cc -std=c11 -O2 -Wall -Wextra -D_GNU_SOURCE -DCOLOR_16_BIT -DM_CORE_GBA \
    -I"$MGBA_DIR/src/include" -I"$MGBA_DIR/build/include" \
    "$HERE/mgba_frames.c" "$MGBA_DIR/build/libmgba.a" \
    $(pkg-config --cflags --libs libpng) -lpthread -lm \
    -o "$OUT_DIR/mgba_frames"
echo "$OUT_DIR/mgba_frames"
