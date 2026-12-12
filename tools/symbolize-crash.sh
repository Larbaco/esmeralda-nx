#!/usr/bin/env bash
# Name the source lines in a crash.txt written by platform/switch/nx_crash.c.
#
# usage: tools/symbolize-crash.sh crash.txt [file.elf]
#   default ELF: build/nx-skeleton/esmeralda-nx-skeleton.elf (the ELF built
#   with the NRO that crashed; the NRO is linked at 0, so base+off is the ELF
#   address). lr and backtrace entries are return addresses, so off-4 (the
#   call instruction) is looked up; a noreturn call at the end of a function
#   would otherwise name the next function.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
crash=$1
elf=${2:-build/nx-skeleton/esmeralda-nx-skeleton.elf}
mapfile -t lines < <(grep -E '^(pc|lr): |^  0x' "$crash" | grep -o '^[a-z ]*\|base+0x[0-9a-f]*' | paste -d' ' - -)
addrs=()
for l in "${lines[@]}"; do
  off=$((${l##*base+}))
  [[ "$l" == pc* ]] || off=$((off - 4))
  addrs+=("$(printf '0x%x' "$off")")
done
[[ ${#addrs[@]} -gt 0 ]] || { echo "no base+ offsets in $crash" >&2; exit 1; }
"$ROOT/tools/dk.sh" aarch64-none-elf-addr2line -f -C -p -e "$elf" "${addrs[@]}" | sed 's|^|  |'
