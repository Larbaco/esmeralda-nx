#!/usr/bin/env python3
"""Draw the companion page's tab icon (the status gem of the header) as a small PNG and print it as the
`<link rel="icon">` line of web/companion/index.html.

usage: python3 -I tools/companion/icon.py [--check web/companion/index.html]

The page declares its own icon so that Chrome has an image to show and does not go looking for /favicon.ico
(its answer would be a 404 in the game's log). The image is drawn here from the gem's own polygons: original
art, no game art. 32 x 32, drawn at 8x and shrunk for smooth edges, a few hundred bytes.
"""
import base64
import io
import sys

from PIL import Image, ImageDraw

S = 8                       # the supersampling factor
N = 32
GREEN, DEEP = (8, 127, 82), (6, 90, 61)
LINE = (70, 98, 124)


def gem() -> bytes:
    # the header's gem, a 24-unit square: the same five polygons as index.html's #gem
    k = N * S / 24.0

    def pts(*p):
        return [(x * k, y * k) for x, y in p]

    img = Image.new("RGBA", (N * S, N * S), (0, 0, 0, 0))

    def layer(points, fill, outline=None, width=0):
        top = Image.new("RGBA", img.size, (0, 0, 0, 0))
        ImageDraw.Draw(top).polygon(points, fill=fill, outline=outline, width=width)
        img.alpha_composite(top)

    layer(pts((12, 2), (21, 9), (12, 22), (3, 9)), GREEN + (255,), LINE + (255,), int(1.5 * k * 0.9))
    layer(pts((12, 2), (3, 9), (12, 9)), (255, 255, 255, 115))
    layer(pts((12, 2), (21, 9), (12, 9)), (255, 255, 255, 38))
    layer(pts((3, 9), (12, 9), (12, 22)), (0, 0, 0, 38))
    layer(pts((21, 9), (12, 9), (12, 22)), (0, 0, 0, 77))
    img = img.resize((N, N), Image.LANCZOS)
    out = io.BytesIO()
    img.save(out, "PNG", optimize=True)
    return out.getvalue()


def link() -> str:
    return '<link rel="icon" type="image/png" sizes="32x32" href="data:image/png;base64,' + base64.b64encode(gem()).decode() + '">'


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--check":
        text = open(sys.argv[2], encoding="utf-8").read()
        sys.exit(0 if link() in text else 1)
    print(link())
