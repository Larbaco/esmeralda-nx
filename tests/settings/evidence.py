#!/usr/bin/env python3
"""Copies the screenshots of a tests/settings/run.sh run that are evidence pictures (docs/evidence/settings) over them, as
8-bit palette PNGs: the way to regenerate a picture that changes on purpose (look at it first).

  tests/settings/evidence.py OUT_DIR NAME...

NAME is one of the screenshots a run left in OUT_DIR, as DIR/NAME with its evidence file: companion/port-bottom ->
host-port-bottom.png, control/control-on -> host-port-control-on.png, control-pt/control-on -> host-port-control-on-pt.png.
"""
import sys
from pathlib import Path

from PIL import Image

out = Path(sys.argv[1])
evidence = Path(__file__).resolve().parents[2] / "docs/evidence/settings"
for name in sys.argv[2:]:
    run, shot = name.split("/")
    im = Image.open(out / run / f"{shot}.png").convert("RGB")
    colors = len(set(im.getdata()))
    palette = im.quantize(colors=max(colors, 2), method=Image.Quantize.FASTOCTREE, dither=Image.Dither.NONE)
    assert palette.convert("RGB").tobytes() == im.tobytes(), name
    target = evidence / f"host-port-{shot.removeprefix('port-')}{'-pt' if run.endswith('-pt') and not shot.endswith('-pt') else ''}.png"
    palette.save(target, optimize=True)
    print(f"{name} -> {target.name}")
