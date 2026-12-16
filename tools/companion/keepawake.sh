#!/usr/bin/env bash
# Regenerates web/companion/keepawake.mp4 and keepawake.webm: one second of a
# 16x16 picture that flips between two near-black greys, no sound. The page's
# "Keep screen on" button plays it muted and looping (what NoSleep.js does with
# its own video): a playing video keeps most phones awake where the Wake Lock
# API is unavailable, as it is on a plain-http LAN address. Original, made here
# from nothing; it needs no licence text.
#   tools/companion/keepawake.sh   (needs ffmpeg with libx264 and libvpx)
set -euo pipefail
OUT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)/web/companion"
src='color=c=0x000000:s=16x16:r=4:d=0.5[a];color=c=0x0a0a0a:s=16x16:r=4:d=0.5[b];[a][b]concat=n=2:v=1:a=0,format=yuv420p'
# -bitexact and no timestamps in the metadata keep the output the same on every run
ffmpeg -hide_banner -loglevel error -y -filter_complex "$src" -c:v libx264 -profile:v baseline -preset veryslow -crf 36 -g 4 \
  -an -movflags +faststart -fflags +bitexact -flags:v +bitexact -map_metadata -1 "$OUT/keepawake.mp4"
ffmpeg -hide_banner -loglevel error -y -filter_complex "$src" -c:v libvpx -b:v 8k -g 4 -an -fflags +bitexact -flags:v +bitexact \
  -map_metadata -1 "$OUT/keepawake.webm"
ls -l "$OUT"/keepawake.*
