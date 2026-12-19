#!/usr/bin/env python3
"""The pictures the companion serves (companion_state_art, platform/companion_state.c), against pret's own pipeline.

  art.py gdb OUT_DIR PRET_DIR     prints a gdb script that calls companion_state_art on the host build and dumps each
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

def constant(pret, header, name):
    """#define NAME VALUE in pret's include/constants/HEADER: a number, or an expression of other constants of it."""
    text = (Path(pret) / "include/constants" / header).read_text()
    value = re.search(rf"^#define {name}\s+(.+?)\s*(?://.*)?$", text, re.M).group(1)
    return eval(re.sub(r"[A-Z_][A-Z0-9_]+", lambda m: str(constant(pret, header, m.group(0))), value), {})


# NAME, kind, id, shiny, the PNG for the pixels, the palette's source (a .pal or a PNG), pixel bytes, or None for "refused"
# (ids that are pret constants are looked up by check() and gdb(): see CONSTANTS)
SPECS = [
    ("frame-0", FRAME, 0, 0, "graphics/text_window/1.png", "graphics/text_window/1.png", 288),
    ("frame-7", FRAME, 7, 0, "graphics/text_window/8.png", "graphics/text_window/8.png", 288),
    ("frame-19", FRAME, 19, 0, "graphics/text_window/20.png", "graphics/text_window/20.png", 288),
    ("frame-20", FRAME, 20, 0, None, None, 0),
    ("frame-huge", FRAME, 100000, 0, None, None, 0),
    ("frame-small", FRAME, 0, 0, None, None, -1),  # a buffer of 319 bytes
    ("front-bulbasaur", FRONT, "SPECIES_BULBASAUR", 0, "graphics/pokemon/bulbasaur/front.png", "graphics/pokemon/bulbasaur/normal.pal", 2048),
    ("front-bulbasaur-alt", FRONT, "SPECIES_BULBASAUR", 1, "graphics/pokemon/bulbasaur/front.png", "graphics/pokemon/bulbasaur/shiny.pal", 2048),
    ("front-mudkip-alt", FRONT, "SPECIES_MUDKIP", 1, "graphics/pokemon/mudkip/front.png", "graphics/pokemon/mudkip/shiny.pal", 2048),
    ("front-egg", FRONT, "SPECIES_EGG", 0, "graphics/pokemon/egg/front.png", "graphics/pokemon/egg/normal.pal", 2048),
    ("front-unown-b", FRONT, "SPECIES_UNOWN_B", 0, "graphics/pokemon/unown/b/front.png", "graphics/pokemon/unown/normal.pal", 2048),
    ("front-poochyena", FRONT, "SPECIES_POOCHYENA", 0, "graphics/pokemon/poochyena/front.png", "graphics/pokemon/poochyena/normal.pal", 2048),
    ("front-blaziken-alt", FRONT, "SPECIES_BLAZIKEN", 1, "graphics/pokemon/blaziken/front.png", "graphics/pokemon/blaziken/shiny.pal", 2048),
    ("front-none", FRONT, 0, 0, None, None, 0),
    ("front-past-unown-z", FRONT, "SPECIES_UNOWN_Z+1", 0, None, None, 0),
    ("front-small", FRONT, "SPECIES_BULBASAUR", 0, None, None, -1),  # a buffer of 2079 bytes
    ("item-potion", ITEM, "ITEM_POTION", 0, "graphics/items/icons/potion.png", "graphics/items/icon_palettes/potion.pal", 288),
    ("item-master-ball", ITEM, "ITEM_MASTER_BALL", 0, "graphics/items/icons/master_ball.png", "graphics/items/icon_palettes/master_ball.pal", 288),
    ("item-none", ITEM, 0, 0, "graphics/items/icons/question_mark.png", "graphics/items/icon_palettes/question_mark.pal", 288),
    ("item-past-the-last", ITEM, "ITEMS_COUNT", 0, None, None, 0),
    ("item-small", ITEM, "ITEM_POTION", 0, None, None, -1),  # a buffer of 319 bytes
    ("trainer-brendan", TRAINER, "TRAINER_PIC_BRENDAN", 0, "graphics/trainers/front_pics/brendan.png", "graphics/trainers/palettes/brendan.pal", 2048),
    ("trainer-may", TRAINER, "TRAINER_PIC_MAY", 0, "graphics/trainers/front_pics/may.png", "graphics/trainers/palettes/may.pal", 2048),
    ("trainer-past-the-last", TRAINER, "TRAINER_PIC_RS_MAY+1", 0, None, None, 0),
    ("trainer-small", TRAINER, "TRAINER_PIC_MAY", 0, None, None, -1),  # a buffer of 2079 bytes
]
CONSTANT_HEADERS = {"SPECIES": "species.h", "ITEM": "items.h", "ITEMS": "items.h", "TRAINER": "trainers.h"}


def ident(pret, value):
    """The number of an id given as an int or as 'CONSTANT' or 'CONSTANT+N' of pret."""
    if isinstance(value, int):
        return value
    name, _, plus = value.partition("+")
    return constant(pret, CONSTANT_HEADERS[name.split("_")[0]], name) + (int(plus) if plus else 0)


def gdb(out, pret):
    lines = ["set pagination off", "set confirm off", "break companion_frame", "run",
             "set $buf = (unsigned char *)malloc(8192)"]
    for name, kind, number, shiny, _src, _pal, size in SPECS:
        cap = 8192 if size >= 0 else {FRAME: 319, FRONT: 2079, ITEM: 319, TRAINER: 2079}[kind]
        lines.append(f"set $n = (int)companion_state_art({kind}, {ident(pret, number)}, {shiny}, $buf, {cap})")
        lines.append(f'printf "ART {name} %d\\n", $n')
        lines.append(f'if $n > 0\n  dump binary memory {out}/art-{name}.bin $buf ($buf + $n)\nend')
    # every picture the game has, normal and rare palette: one that fails to decode is a picture missing on the phone
    lines += ["set $i = 1", "set $bad = 0",
              "while $i <= 437", "  if (int)companion_state_art(2, $i, 0, $buf, 8192) != 2080 || (int)companion_state_art(2, $i, 1, $buf, 8192) != 2080",
              "    printf \"BAD front %d\\n\", $i", "    set $bad = $bad + 1", "  end", "  set $i = $i + 1", "end",
              "set $i = 0", "while $i < 377", "  if (int)companion_state_art(3, $i, 0, $buf, 8192) != 320",
              "    printf \"BAD item %d\\n\", $i", "    set $bad = $bad + 1", "  end", "  set $i = $i + 1", "end",
              "set $i = 0", "while $i < 93", "  if (int)companion_state_art(4, $i, 0, $buf, 8192) != 2080",
              "    printf \"BAD trainer %d\\n\", $i", "    set $bad = $bad + 1", "  end", "  set $i = $i + 1", "end",
              "set $i = 0", "while $i < 20", "  if (int)companion_state_art(1, $i, 0, $buf, 8192) != 320",
              "    printf \"BAD frame %d\\n\", $i", "    set $bad = $bad + 1", "  end", "  set $i = $i + 1", "end",
              'printf "ALL bad=%d\\n", $bad']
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
        if size < 0:
            size = 0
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
    bad = re.search(r"^ALL bad=(\d+)$", (out / "art.out").read_text(), re.M)
    if bad is None or bad.group(1) != "0":
        errors.append("a picture of the game does not decode: " + ", ".join(re.findall(r"^BAD .*$", (out / "art.out").read_text(), re.M)[:10]))
    for name in ("null-buffer", "bad-kind"):
        if sizes.get(name) != 0:
            errors.append(f"{name}: answered {sizes.get(name)}, want 0")
    for e in errors:
        print(e)
    print(("FAIL" if errors else "ok") + f": {len(SPECS)} pictures against pret's gbagfx and all 437 front pictures in both palettes, "
          f"376 item icons, 93 trainer pictures and 20 frames decode, {len(errors)} mismatches")
    return 1 if errors else 0


if __name__ == "__main__":
    if len(sys.argv) == 4 and sys.argv[1] == "gdb":
        gdb(sys.argv[2], sys.argv[3])
    elif len(sys.argv) == 4 and sys.argv[1] == "check":
        sys.exit(check(sys.argv[2], sys.argv[3]))
    else:
        sys.exit(__doc__)
