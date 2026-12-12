#!/usr/bin/env bash
# Run a command inside the devkitA64 docker image, with the repo at /src.
#
#   tools/dk.sh cmake -S platform/switch/skeleton -B build/nx-skeleton \
#       -DCMAKE_TOOLCHAIN_FILE=/opt/devkitpro/cmake/Switch.cmake
#
# Adapted from dw3-switch tools/dk.sh (MIT, same owner). The image is pinned by
# digest (= tag 20260219: devkitA64 r29.2, gcc 15.2, libnx 4.12, SDL2 2.28.5
# portlib), so a pulled `latest` cannot change the toolchain under us.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
IMAGE="${NX_DK_IMAGE:-devkitpro/devkita64@sha256:1fc388c3a0d34bd2045a6dadcb1020e069d5f876a187fd705de14b4440c00282}"

if [[ $# -lt 1 ]]; then
  echo "usage: $0 <command> [args...]" >&2
  exit 1
fi
command -v docker >/dev/null || { echo "docker is required" >&2; exit 1; }
docker image inspect "$IMAGE" >/dev/null 2>&1 || docker pull "$IMAGE" >/dev/null

# Rootless docker maps container root to the invoking user, so files the
# build writes stay ours; with a rootful daemon, run as the invoking user.
user_args=()
docker info --format '{{.SecurityOptions}}' 2>/dev/null | grep -q rootless || user_args=(-u "$(id -u):$(id -g)")
tty_args=()
[[ -t 1 ]] && tty_args=(-t)
exec docker run --rm "${tty_args[@]}" "${user_args[@]}" \
  -e DEVKITPRO=/opt/devkitpro -e PYTHONDONTWRITEBYTECODE=1 \
  -e PATH="/opt/devkitpro/tools/bin:/opt/devkitpro/devkitA64/bin:/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin" \
  -v "$ROOT:/src" -w /src \
  "$IMAGE" "$@"
