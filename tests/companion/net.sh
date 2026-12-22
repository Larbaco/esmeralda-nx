#!/usr/bin/env bash
# The companion's server thread (platform/companion_net.c with the host OS layer
# and the mailbox), tested alone: no ROM, no game build.
#   0. tests/companion/auth_test.c: the PIN, the tokens and the limits of phone control (docs/COMPANION.md, "The PIN");
#   1. build tests/companion/net/driver.c, a fake game thread around the real
#      server, twice: plain (counting allocations) and under ASan + UBSan; and
#      the request parser's fuzz harness under ASan + UBSan;
#   2. fuzz the parser in this process (random and mutated requests, every
#      prefix of each: a verdict never changes as bytes arrive);
#   3. run tests/companion/net/test_net.py against both drivers: routes,
#      headers and refusals, freshness, event streams, slow, silent and stalled
#      clients, address changes and listener rebuilds, port fallback, stop in
#      under 300 ms, 200 simultaneous connects, hostile bytes. The plain pass
#      also waits the minute for the `stats 60s:` line.
# usage: tests/companion/net.sh [OUT_DIR]
# A longer fuzz: COMPANION_NET_FUZZ_INPUTS=2000000 COMPANION_NET_FUZZ_SCALE=10 tests/companion/net.sh
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
OUT="$(realpath -m "${1:-$ROOT/build/companion-net}")"
CC="${CC:-cc}"
rm -rf "$OUT"
mkdir -p "$OUT"
failed=0

check() { # check NAME COMMAND...
  if "${@:2}"; then echo "PASS $1"; else echo "FAIL $1"; failed=1; fi
}

P="$ROOT/platform"
T="$ROOT/tests/companion/net"
WARN=(-std=gnu17 -Wall -Wextra -Wshadow -pthread "-I$P")
SAN=(-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=undefined)
LIB=("$T/assets.c" "$T/control_stub.c" "$P/companion_os_host.c" "$P/companion_mailbox.c" "$P/companion_auth.c" "$P/companion_request.c")

build() { # build NAME COMMAND...: the compiler's output goes to OUT/NAME.build.log
  "${@:2}" > "$OUT/$1.build.log" 2>&1
}
check "1 the server builds clean (-Wall -Wextra -Wshadow)" build plain \
  "$CC" "${WARN[@]}" -O2 -g -DCOUNT_ALLOC -Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=free,--wrap=send,--wrap=socket,--wrap=accept,--wrap=close \
  -o "$OUT/driver" "$T/driver.c" "$P/companion_net.c" "${LIB[@]}"
check "1 the same under ASan and UBSan" build asan \
  "$CC" "${WARN[@]}" "${SAN[@]}" -Wl,--wrap=send -o "$OUT/driver-asan" "$T/driver.c" "$P/companion_net.c" "${LIB[@]}"
# The thirty-wrong-PINs kill cannot be reached in real time (ten wrong PINs lock pairing for 15 minutes), so one extra
# driver is built with the two lockouts out of the way; nothing else differs (docs/COMPANION.md, "Tests and evidence").
check "1 the driver for the kill test builds (AUTH_PEER_FAILS and AUTH_GLOBAL_FAILS out of the way)" build kill \
  "$CC" "${WARN[@]}" -O2 -g -DAUTH_PEER_FAILS=1000 -DAUTH_GLOBAL_FAILS=1000 -Wl,--wrap=send -o "$OUT/driver-kill" "$T/driver.c" "$P/companion_net.c" "${LIB[@]}"
check "1 the parser's fuzz harness builds" build fuzz \
  "$CC" "${WARN[@]}" "${SAN[@]}" -o "$OUT/fuzz-parse" "$T/fuzz_parse.c" "${LIB[@]}"
if [[ "$failed" != 0 ]]; then
  cat "$OUT"/*.build.log >&2
  exit 1
fi

# The PIN, the tokens and every limit of docs/COMPANION.md, "The PIN" against a fake clock and a fake random source (no network, no game).
check "1 auth_test builds under ASan and UBSan" build auth \
  "$CC" "${WARN[@]}" "${SAN[@]}" -o "$OUT/auth_test" "$ROOT/tests/companion/auth_test.c" "$P/companion_auth.c"
check "1 the PIN, the tokens, the lockouts, the kill, the rates and a new PIN, against a fake clock" "$OUT/auth_test"

# The server's own code allocates nothing after it starts: none of these calls
# may appear in it (the plain driver also counts them while it runs).
check "1 companion_net.c and companion_request.c have no allocation calls" bash -c \
  "! grep -nE '\\b(malloc|calloc|realloc|strdup|asprintf|getifaddrs)\\b|\\bfree *\\(' '$P/companion_net.c' '$P/companion_request.c'"

# Pass 2 runs beside the socket tests: it is CPU only.
FUZZ_INPUTS="${COMPANION_NET_FUZZ_INPUTS:-150000}"
"$OUT/fuzz-parse" "$FUZZ_INPUTS" 20261216 > "$OUT/fuzz-parse.log" 2>&1 &
fuzz_pid=$!

mkdir -p "$OUT/plain" "$OUT/asan"
python3 -I "$T/test_net.py" "$OUT/driver" "$OUT/plain" --label plain --alloc --kill-driver "$OUT/driver-kill" > "$OUT/plain.txt" 2>&1 &
plain_pid=$!
python3 -I "$T/test_net.py" "$OUT/driver-asan" "$OUT/asan" --label asan --quick --kill-driver "$OUT/driver-kill" > "$OUT/asan.txt" 2>&1 &
asan_pid=$!
wait "$asan_pid" || failed=1
wait "$plain_pid" || failed=1
fuzz_result() { wait "$fuzz_pid"; local rc=$?; cat "$OUT/fuzz-parse.log"; return "$rc"; }
check "2 parser fuzz: $FUZZ_INPUTS inputs, every prefix of each, ASan + UBSan" fuzz_result
cat "$OUT/asan.txt" "$OUT/plain.txt"
grep -q '^FAIL' "$OUT/asan.txt" "$OUT/plain.txt" && failed=1
exit "$failed"
