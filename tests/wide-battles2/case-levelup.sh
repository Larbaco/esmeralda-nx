# Sourced by run.sh. The level-up banner in a real battle (levelup.replay),
# no longer forced in gdb: TORCHIC, holding an EXP. SHARE and never sent in,
# is 1 EXP short of level 11 when COMBUSKEN beats a wild Pokemon. Its banner
# (BG2, x 416 to 512 of a 512-dot map) slides in from the frame's right
# edge, with the level-up box (BG1, patch 0091) beside it.
if wanted levelup; then
  fixture levelup party:0 \
    mon:0:SPECIES_COMBUSKEN:20:MOVE_EMBER/MOVE_SCRATCH/MOVE_DOUBLE_KICK/MOVE_GROWL \
    mon:1:SPECIES_TORCHIC:10:MOVE_SCRATCH/MOVE_GROWL:ITEM_EXP_SHARE exp:1:1 warp:MAP_ROUTE104:2:8
  if play levelup levelup "$OUT/levelup.sav" 1; then
    check "levelup: the level-up box logged (BG1 margins empty)" logged levelup "battle: level-up box, BG1 margins empty"
    # While sliding, the banner shows in the right margin before the screen:
    # its rows there differ from the frame before it came.
    check "levelup: the banner enters through the right margin" python3 -I - \
      "$OUT/levelup/trace/banner-in.png" "$OUT/levelup/trace/banner-sliding.png" <<'EOF_PY'
import sys
from PIL import Image
before, sliding = (Image.open(p).convert("RGB") for p in sys.argv[1:])
box = (262, 0, 284, 24)
sys.exit(0 if before.crop(box).tobytes() != sliding.crop(box).tobytes() else 1)
EOF_PY
  fi
fi
