# Sourced by run.sh. A double battle with EFFECTIVENESS ON (double.replay):
# Route 104's twins GINA & MIA (SEEDOT, LOTAD) against COMBUSKEN and
# MARSHTOMP at level 20. The icons follow the target cursor: EMBER is super
# effective on SEEDOT (the default target), not very on the partner
# MARSHTOMP, neutral on LOTAD, super again after B; MARSHTOMP's WATER GUN
# is not very effective on SEEDOT.
if wanted double; then
  fixture double party:0 \
    mon:0:SPECIES_COMBUSKEN:20:MOVE_EMBER/MOVE_SCRATCH/MOVE_DOUBLE_KICK/MOVE_GROWL \
    mon:1:SPECIES_MARSHTOMP:20:MOVE_WATER_GUN/MOVE_TACKLE/MOVE_MUD_SHOT/MOVE_GROWL \
    warp:MAP_ROUTE104:25:16
  if play double double "$OUT/double.sav" 2 "" 'qol_move_effectiveness=on\n'; then
    check "double: a double battle" grep -q "battle: trainer SEEDOT L6 vs COMBUSKEN L20" "$OUT/double/trace.out"
    check "double: the icons follow the target cursor" python3 -I - "$OUT/double/trace.out" "$OUT/double/trace.err" <<'EOF_PY'
import re, sys
# The replay's log lines (stdout) and the qol lines (stderr), by frame.
events = []
for line in open(sys.argv[1]):
    m = re.match(r"\s*(\d+)  # (.*)", line)
    if m:
        events.append((int(m.group(1)), 0, m.group(2)))
for line in open(sys.argv[2]):
    m = re.match(r"qol: effectiveness move=(\w+) vs types=(\S+) -> (.*) at frame (\d+)", line)
    if m:
        events.append((int(m.group(4)), 1, f"{m.group(1)} {m.group(2)} {m.group(3)}"))
events = [e[2] for e in sorted(events)]
want = ["EMBER GRASS,GRASS super", "COMBUSKEN's moves against SEEDOT",
        "EMBER WATER,GROUND not very", "the target cursor on MARSHTOMP",
        "EMBER WATER,GRASS neutral", "the target cursor on LOTAD",
        "EMBER GRASS,GRASS super", "back to the move menu",
        "WATER_GUN GRASS,GRASS not very", "MARSHTOMP's moves against SEEDOT"]
it = iter(events)
missing = [w for w in want if not any(e == w for e in it)]
print("missing in order:", missing)
sys.exit(1 if missing else 0)
EOF_PY
    check "double: the icon changes with the target (pixels)" \
      python3 -I -c 'import sys; from PIL import Image; a,b=(Image.open(p).convert("RGB") for p in sys.argv[1:]); sys.exit(0 if a.crop((0,112,a.width,160)).tobytes()!=b.crop((0,112,b.width,160)).tobytes() else 1)' \
      "$OUT/double/trace/target-seedot.png" "$OUT/double/trace/target-marshtomp.png"
  fi
fi
