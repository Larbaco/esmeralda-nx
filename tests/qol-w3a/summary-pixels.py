"""Pixel checks on the summary screen's screenshots (tests/qol-w3a/summary.sh).

  summary-pixels.py only A.png B.png X0,Y0,X1,Y1...   every pixel that differs
        lies inside one of the rectangles, and some pixel does
  summary-pixels.py except A.png B.png X0,Y0,X1,Y1...   every pixel that differs
        lies inside one of the rectangles (none need differ)
  summary-pixels.py differs A.png B.png X0,Y0,X1,Y1   some pixel inside the rectangle differs
  summary-pixels.py same A.png B.png X0,Y0,X1,Y1   every pixel inside the rectangle is equal
  summary-pixels.py color IMG.png red|blue X0,Y0,X1,Y1...   a rectangle has a
        pixel of that text color

Rectangles are in GBA frame dots (240x160, X1 and Y1 included); a wider
frame is the same picture pillarboxed, so the left margin is skipped.
"""
import sys
from PIL import Image

GBA_WIDTH = 240


def load(path):
    image = Image.open(path).convert("RGB")
    margin = (image.width - GBA_WIDTH) // 2
    return image.crop((margin, 0, margin + GBA_WIDTH, image.height))


def rect(text):
    return tuple(int(v) for v in text.split(","))


def only(a_path, b_path, rects, need_difference):
    a, b = load(a_path), load(b_path)
    if a.size != b.size:
        return False
    differing = [(x, y) for y in range(a.height) for x in range(a.width) if a.getpixel((x, y)) != b.getpixel((x, y))]
    outside = [p for p in differing if not any(r[0] <= p[0] <= r[2] and r[1] <= p[1] <= r[3] for r in rects)]
    if outside:
        print("differs outside the rectangles at", outside[:5], file=sys.stderr)
    return (bool(differing) or not need_difference) and not outside


def differs(a_path, b_path, area):
    a, b = load(a_path), load(b_path)
    x0, y0, x1, y1 = area
    return a.size == b.size and any(a.getpixel((x, y)) != b.getpixel((x, y))
                                    for y in range(y0, y1 + 1) for x in range(x0, x1 + 1))


def same(a_path, b_path, area):
    return a_path != b_path and not differs(a_path, b_path, area) and load(a_path).size == load(b_path).size


def color(path, name, areas):
    image = load(path)
    for x0, y0, x1, y1 in areas:
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                r, g, b = image.getpixel((x, y))
                if name == "red" and r > 200 and g < 60 and b < 60:
                    return True
                if name == "blue" and b > 150 and r < 40 and 100 < g < 180:
                    return True
    return False


def main():
    if sys.argv[1] in ("only", "except"):
        ok = only(sys.argv[2], sys.argv[3], [rect(r) for r in sys.argv[4:]], sys.argv[1] == "only")
    elif sys.argv[1] == "differs":
        ok = differs(sys.argv[2], sys.argv[3], rect(sys.argv[4]))
    elif sys.argv[1] == "same":
        ok = same(sys.argv[2], sys.argv[3], rect(sys.argv[4]))
    else:
        ok = color(sys.argv[2], sys.argv[3], [rect(r) for r in sys.argv[4:]])
    sys.exit(0 if ok else 1)


try:
    main()
except FileNotFoundError as error:  # the replay failed before its screenshot
    sys.exit(f"summary-pixels.py: {error}")
