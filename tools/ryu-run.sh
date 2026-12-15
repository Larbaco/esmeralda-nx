#!/usr/bin/env bash
# Run an NRO in Ryujinx (Ryubing build) on a private Xvfb display, with an
# isolated Ryujinx root, drive it with scripted keys, and collect the run's
# log folder from the emulated SD card.
#
# usage: tools/ryu-run.sh [--docked] [--nro FILE] [--flags "TOKENS"] \
#                         [--args "OPTIONS"] [--out DIR] <label> <seconds> "<actions>"
#
#   --docked     docked mode (1920x1080); default handheld (1280x720)
#   --nro FILE   default build/nx-skeleton/esmeralda-nx-skeleton.nro
#   --flags S    written to sdmc:/switch/esmeralda-nx/skeleton-flags.txt
#                (removed when not given)
#   --args S     the game's options (esmeraldanx.nro), written to
#                sdmc:/switch/esmeralda-nx/args.txt (removed when not given)
#   --out DIR    evidence dir; default ~/.cache/esmeralda-nx/ryu-evidence/<label>
#   <seconds>    wall-clock limit counted from launch; the run also ends when
#                the guest logs "exit: done" or "CRASH:"
#   Output: summary.txt (with host CPU load), guest-logs/, host-cpu.log
#   (epoch, busy %, CPU PSI avg10 every 0.25 s), ryujinx.out, screenshots.
#   actions      space-separated, run in order after the window appears:
#                  sleep:N    wait N seconds
#                  key:K      tap X key K          down:K / up:K  hold / release
#                  shot:NAME  Ryujinx screenshot (F8, guest resolution) plus an
#                             X root grab, saved as NAME.png / NAME-x11.png
#                Keys are X keysyms; see "Keyboard" below for what they press.
#
# Keyboard (the isolated root's Config.json, player 1, Pro Controller):
#   Z=A  X=B  C=X  V=Y  E=L  U=R  Q=ZL  O=ZR  equal=Plus  minus=Minus
#   arrows=D-pad  W/A/S/D=left stick  I/J/K/L=right stick
#   Ryujinx hotkeys: F4 hide UI (sent once at start), F8 screenshot.
#
# Environment (all optional):
#   RYU_BIN   the Ryujinx (Ryubing) executable; default `Ryujinx` on PATH
#   RYU_ROOT  the isolated Ryujinx root; default ${TMPDIR:-/tmp}/esmeralda-ryu
#   RYU_SEED  a Ryujinx root with keys, firmware and Config.json, copied into
#             RYU_ROOT on first use; default ${TMPDIR:-/tmp}/emerald-ryu
#
# The display is Xvfb, never the user's screen. Audio is Ryujinx's Dummy
# backend: its audio renderer still runs on a real-time clock, so the guest
# consumes samples at 48 kHz and underruns are real, but nothing is audible.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
RYU="${RYU_BIN:-Ryujinx}"
R="${RYU_ROOT:-${TMPDIR:-/tmp}/esmeralda-ryu}"
SEED="${RYU_SEED:-${TMPDIR:-/tmp}/emerald-ryu}"
export DOTNET_ROOT="${DOTNET_ROOT:-$HOME/.dotnet}"

docked=0
nro="$ROOT/build/nx-skeleton/esmeralda-nx-skeleton.nro"
flags=""
have_flags=0
game_args=""
have_args=0
out=""
while [[ $# -gt 0 && "$1" == --* ]]; do
  case "$1" in
    --docked) docked=1; shift ;;
    --nro) nro="$2"; shift 2 ;;
    --flags) flags="$2"; have_flags=1; shift 2 ;;
    --args) game_args="$2"; have_args=1; shift 2 ;;
    --out) out="$2"; shift 2 ;;
    *) echo "unknown option $1" >&2; exit 2 ;;
  esac
done
[[ $# -eq 3 ]] || { sed -n '2,30p' "$0" >&2; exit 2; }
label=$1; secs=$2; actions=$3
out="${out:-$HOME/.cache/esmeralda-nx/ryu-evidence/$label}"
[[ -f "$nro" ]] || { echo "no NRO at $nro" >&2; exit 1; }

# One-time: the isolated root takes keys, firmware and config from the seed,
# but none of its SD card (that holds another project's ROM and BIOS).
if [[ ! -d "$R" ]]; then
  [[ -d "$SEED" ]] || { echo "no Ryujinx root at $R and no seed at $SEED (set RYU_ROOT or RYU_SEED)" >&2; exit 1; }
  rsync -a --exclude '/sdcard/switch/*' --exclude '/screenshots/*' "$SEED/" "$R/"
  echo "created isolated Ryujinx root $R from $SEED" >&2
fi

SD="$R/sdcard/switch/esmeralda-nx"
mkdir -p "$SD" "$out"
find "$out" -mindepth 1 -delete
python3 - "$R/Config.json" "$docked" <<'EOF'
import json, sys
path, docked = sys.argv[1], sys.argv[2] == "1"
c = json.load(open(path))
c.update(docked_mode=docked, audio_backend="Dummy", enable_vsync=False,
         show_confirm_exit=False, check_updates_on_start=False)
# Every log class but Kernel: Ryujinx warns "Unknown ThreadType struct
# version" on each context switch of a libnx thread (~12 lines per frame),
# which costs host time inside the measured frames. Guest
# svcOutputDebugString lines are class KernelSvc and stay.
classes = """Application Audio AudioRenderer Configuration Cpu Emulation FFmpeg GdbStub
Font Gpu Hid Host1x KernelIpc KernelScheduler KernelSvc Loader ModLoader Nvdec Ptc
Service ServiceAcc ServiceAm ServiceApm ServiceAudio ServiceBcat ServiceBsd ServiceBtm
ServiceCaps ServiceEctx ServiceFatal ServiceFriend ServiceFs ServiceHid ServiceIrs
ServiceLdn ServiceLdr ServiceLm ServiceMii ServiceMm ServiceMnpp ServiceNfc ServiceNfp
ServiceNgct ServiceNifm ServiceNim ServiceNotification ServiceNs ServiceNsd ServiceNtc
ServiceNv ServiceOlsc ServicePctl ServicePcv ServicePl ServicePrepo ServicePsm
ServicePtm ServiceSet ServiceSfdnsres ServiceSm ServiceSsl ServiceSss ServiceTime
ServiceVi SurfaceFlinger TamperMachine UI Vic""".split()
c["logging_filtered_classes"] = classes
json.dump(c, open(path, "w"), indent=2)
EOF

cp -f "$nro" "$SD/"
nro_guest="$SD/$(basename "$nro")"
if [[ $have_flags -eq 1 ]]; then
  printf '%s\n' "$flags" > "$SD/skeleton-flags.txt"
else
  rm -f "$SD/skeleton-flags.txt"
fi
if [[ $have_args -eq 1 ]]; then
  printf '%s\n' "$game_args" > "$SD/args.txt"
else
  rm -f "$SD/args.txt"
fi
before=$(cat "$SD/logs/latest.txt" 2>/dev/null || true)
shots="$R/screenshots"
mkdir -p "$shots"
find "$shots" -mindepth 1 -delete
logs_dir="$R/Logs"
mkdir -p "$logs_dir"
log_mark="$out/.start"
touch "$log_mark"

inner="$out/.inner.sh"
cat > "$inner" <<EOT
#!/usr/bin/env bash
export XDG_RUNTIME_DIR="$out/.xdg"; mkdir -p "\$XDG_RUNTIME_DIR"; chmod 700 "\$XDG_RUNTIME_DIR"
nice -n 10 "$RYU" -r "$R" --use-main-config "$nro_guest" > "$out/ryujinx.out" 2>&1 &
pid=\$!
t0=\$(date +%s)
W=""
for _ in \$(seq 60); do
  W=\$(xdotool search --name "Ryujinx" 2>/dev/null | head -1 || true)
  [[ -n "\$W" ]] && break
  sleep 1
done
[[ -n "\$W" ]] || { echo "no Ryujinx window" >&2; kill \$pid; exit 1; }
sleep 12
xdotool windowmove \$W 0 0 windowsize \$W 1280 720; sleep 1
xdotool windowfocus --sync \$W; xdotool key F4
# The guest's own boot.log on the SD: this Ryubing build writes its log to
# ~/.config/Ryujinx/Logs whatever the root, where another run's lines mix in.
guest_log() {
  local run
  run=\$(cat "$SD/logs/latest.txt" 2>/dev/null || true)
  [[ -n "\$run" && "\$run" != "$before" ]] && cat "$SD/logs/\$run/boot.log" 2>/dev/null || true
}
for a in $actions; do
  case \$a in
    sleep:*) sleep \${a#sleep:} ;;
    key:*) xdotool windowfocus --sync \$W; xdotool key \${a#key:} ;;
    down:*) xdotool windowfocus --sync \$W; xdotool keydown \${a#down:} ;;
    up:*) xdotool keyup \${a#up:} ;;
    shot:*) n=\${a#shot:}
            xdotool windowfocus --sync \$W; xdotool key F8; sleep 1
            f=\$(ls -t "$shots" 2>/dev/null | head -1 || true)
            [[ -n "\$f" ]] && mv "$shots/\$f" "$out/\$n.png"
            import -display \$DISPLAY -window root "$out/\$n-x11.png" ;;
  esac
done
while [[ \$((\$(date +%s) - t0)) -lt $secs ]] && kill -0 \$pid 2>/dev/null; do
  guest_log | grep -q -e 'exit: done' -e 'CRASH:' && { sleep 2; break; }
  sleep 1
done
import -display \$DISPLAY -window root "$out/end-x11.png"
kill \$pid 2>/dev/null; sleep 3; kill -9 \$pid 2>/dev/null || true
EOT
chmod +x "$inner"
# Host CPU during the run, every 0.25 s: whole-host busy %, CPU pressure
# (PSI some avg10) and memory pressure (PSI full avg10: all tasks stalled on
# memory, e.g. swapping). Frame-time bursts in this harness line up with the host's
# cores saturated by other work, so each run reports it next to its numbers.
(
  prev=($(head -1 /proc/stat))
  while true; do
    sleep 0.25
    cur=($(head -1 /proc/stat))
    idle=$(( cur[4] + cur[5] - prev[4] - prev[5] ))
    tot=0; for i in 1 2 3 4 5 6 7 8; do tot=$(( tot + cur[i] - prev[i] )); done
    echo "$(date +%s.%N | cut -c1-14) $(( tot > 0 ? 100 * (tot - idle) / tot : 0 )) $(awk '/some/ {sub("avg10=","",$2); print $2}' /proc/pressure/cpu) $(awk '/full/ {sub("avg10=","",$2); print $2}' /proc/pressure/memory)"
    prev=("${cur[@]}")
  done
) > "$out/host-cpu.log" 2>/dev/null &
sampler=$!
xvfb-run -a -s "-screen 0 1280x720x24" "$inner" || true
kill "$sampler" 2>/dev/null || true
rm -rf "$out/.xdg"

after=$(cat "$SD/logs/latest.txt" 2>/dev/null || true)
{
  echo "label: $label  mode: $([[ $docked -eq 1 ]] && echo docked || echo handheld)  flags: ${flags:-none}  args: ${game_args:-none}"
  echo "nro: $nro ($(sha1sum < "$nro" | cut -c1-12))"
  echo "guest run: ${after:-none} (before: ${before:-none})"
} > "$out/summary.txt"
if [[ -n "$after" && "$after" != "$before" ]]; then
  cp -a "$SD/logs/$after" "$out/guest-logs"
fi
find "$logs_dir" "$HOME/.config/Ryujinx/Logs" -newer "$log_mark" -name '*.log' -exec cp {} "$out/ryujinx.log" \; 2>/dev/null || true
rm -f "$log_mark" "$inner"
LC_ALL=C awk '{ n++; s += $2; if ($2 >= 95) hot++; if ($3 > p) p = $3; if ($4 > m) m = $4 }
     END { if (n) printf "host cpu: mean %.0f%% busy, %.1f s at >=95%%, cpu pressure avg10 max %.1f%% (%d cpus), memory pressure full avg10 max %.1f%%\n",
           s / n, hot * 0.25, p, '"$(nproc)"', m }' "$out/host-cpu.log" >> "$out/summary.txt"
if [[ -f "$out/guest-logs/boot.log" ]]; then
  grep -E 'video:|audio:|exit:|ff:|pace:|crash:|heap probe|applet:|skeleton:|game:' "$out/guest-logs/boot.log" >> "$out/summary.txt" || true
fi
cat "$out/summary.txt"
