#!/usr/bin/env python3
"""The pictures the companion serves (companion_state_art, platform/companion_state.c), against pret's own pipeline.

  art.py gdb OUT_DIR              prints a gdb script that calls companion_state_art on the host build and dumps each
                                  answer to OUT_DIR/art-NAME.bin (and its size to stdout as "ART NAME N")
  art.py check OUT_DIR PRET_DIR   compares every dump with what pret's gbagfx makes of the same picture's PNG
                                  (the palette as .gbapal, the pixels as .4bpp), and the refusals

An answer is 32 bytes of palette and then the pixels in 8x8 tiles. The expected bytes are never taken from the game:
they are converted from the PNGs of the patched pret copy by pret's own tool. Prints one line per mismatch and exits 1
if there is any.
"""
import re
import subprocess
import sys
import tempfile
from pathlib import Path

# kind numbers of companion_net.h's enum companion_art_kind
FRAME, FRONT, ITEM, TRAINER = 1, 2, 3, 4

# NAME, kind, id, shiny, the PNG for the pixels, the palette's source (a .pal or a PNG), pixel bytes, or None for "refused"
SPECS = [
    ("frame-0", FRAME, 0, 0, "graphics/text_window/1.png", "graphics/text_window/1.png", 288),
    ("frame-7", FRAME, 7, 0, "graphics/text_window/8.png", "graphics/text_window/8.png", 288),
    ("frame-19", FRAME, 19, 0, "graphics/text_window/20.png", "graphics/text_window/20.png", 288),
    ("frame-20", FRAME, 20, 0, None, None, 0),
    ("frame-huge", FRAME, 100000, 0, None, None, 0),
    ("frame-small", FRAME, 0, 0, None, None, -1),  # a buffer of 319 bytes
]


def gdb(out):
    lines = ["set pagination off", "set confirm off", "break companion_frame", "run",
             "set $buf = (unsigned char *)malloc(8192)"]
    for name, kind, ident, shiny, *_rest in SPECS:
        cap = 319 if name.endswith("-small") else 8192
        lines.append(f"set $n = (int)companion_state_art({kind}, {ident}, {shiny}, $buf, {cap})")
        lines.append(f'printf "ART {name} %d\\n", $n')
        lines.append(f'if $n > 0\n  dump binary memory {out}/art-{name}.bin $buf ($buf + $n)\nend')
    lines += ['printf "ART null-buffer %d\\n", (int)companion_state_art(1, 0, 0, 0, 8192)',
              'printf "ART bad-kind %d\\n", (int)companion_state_art(99, 0, 0, $buf, 8192)', "kill", "quit"]
    print("\n".join(lines))


def convert(pret, gbagfx, src, kind):
    """pret's gbagfx: kind 4bpp from a PNG, gbapal from a PNG or a .pal."""
    with tempfile.TemporaryDirectory(dir=Path(pret).parent) as tmp:
        out = Path(tmp) / f"x.{kind}"
        subprocess.run([gbagfx, str(Path(pret) / src), str(out)], check=True, capture_output=True)
        return out.read_bytes()


def check(out, pret):
    out, errors = Path(out), []
    gbagfx = str(Path(pret) / "tools/gbagfx/gbagfx")
    sizes = {m[0]: int(m[1]) for m in re.findall(r"^ART (\S+) (-?\d+)$", (out / "art.out").read_text(), re.M)}
    for name, kind, ident, shiny, pixels_src, pal_src, size in SPECS:
        got = sizes.get(name)
        if pixels_src is None:
            if got != 0:
                errors.append(f"{name}: answered {got}, want a refusal (0)")
            continue
        if got != 32 + size:
            errors.append(f"{name}: {got} bytes, want {32 + size}")
            continue
        data = (out / f"art-{name}.bin").read_bytes()
        want_pal = convert(pret, gbagfx, pal_src, "gbapal")
        want_pix = convert(pret, gbagfx, pixels_src, "4bpp")
        if data[:32] != want_pal[:32]:
            errors.append(f"{name}: the palette differs from pret's")
        if data[32:] != want_pix[:size]:
            errors.append(f"{name}: the pixels differ from pret's ({len(want_pix)} bytes of 4bpp)")
    for name in ("null-buffer", "bad-kind"):
        if sizes.get(name) != 0:
            errors.append(f"{name}: answered {sizes.get(name)}, want 0")
    for e in errors:
        print(e)
    print(("FAIL" if errors else "ok") + f": {len(SPECS)} pictures against pret's gbagfx, {len(errors)} mismatches")
    return 1 if errors else 0


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "gdb":
        gdb(sys.argv[2])
    elif len(sys.argv) == 4 and sys.argv[1] == "check":
        sys.exit(check(sys.argv[2], sys.argv[3]))
    else:
        sys.exit(__doc__)
