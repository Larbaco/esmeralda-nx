#!/usr/bin/env python3
"""Draws the Hoenn region map from what the companion server serves (GET /api/region) and what the snapshot says about it (where.cell,
where.marks), with PIL: the way to LOOK at the real answer. The page (web/companion/map.js) does the same in JavaScript.

The picture is the game's own art, read from the player's ROM: write OUT.png only to a private folder outside the repository
(/mnt/cabal/tmp/esmeralda-companion-evidence-private/ on the owner's machine). Never commit it.

usage: render-region.py PORT OUT.png [--zoom N] [--raw OUT.bin]

GET /api/region is the picture the game's own tables hold (filled from the owner's ROM at start-up): the layout is in
platform/companion_state.c. GET /api/state has where.cell (the PokeNav's icon tile) and where.marks (the towns and
the Frontier and Southern Island the game marks). Nothing of the game's art is stored anywhere but the output.
"""
import http.client
import json
import struct
import sys

from PIL import Image, ImageDraw

port = int(sys.argv[1])
out = sys.argv[2]
zoom = int(sys.argv[sys.argv.index("--zoom") + 1]) if "--zoom" in sys.argv else 4


def get(path):
    c = http.client.HTTPConnection("127.0.0.1", port, timeout=20)
    c.request("GET", path)
    r = c.getresponse()
    body = r.read()
    c.close()
    return r.status, dict(r.getheaders()), body


st, hd, blob = get("/api/region")
assert st == 200, st
if "--raw" in sys.argv:
    open(sys.argv[sys.argv.index("--raw") + 1], "wb").write(blob)
assert blob[:4] == b"HRM1", blob[:4]
tw, th, ox, oy, cols, rows, first, ncol = blob[4:12]
ntiles, nsec = struct.unpack_from("<HH", blob, 12)
at = 16
pal = struct.unpack_from("<%dH" % ncol, blob, at)
at += ncol * 2
tiles = blob[at:at + ntiles * 64]
at += ntiles * 64
tmap = blob[at:at + tw * th]
at += tw * th
grid = blob[at:at + cols * rows]
at += cols * rows
sections = [blob[at + 4 * i:at + 4 * i + 4] for i in range(nsec)]
assert at + 4 * nsec == len(blob), (at + 4 * nsec, len(blob))


def rgb(c):  # BGR555 to RGB888
    return ((c & 31) * 255 // 31, ((c >> 5) & 31) * 255 // 31, ((c >> 10) & 31) * 255 // 31)


img = Image.new("RGB", (tw * 8, th * 8), (0, 0, 0))
px = img.load()
for ty in range(th):
    for tx in range(tw):
        t = tmap[ty * tw + tx]
        for y in range(8):
            for x in range(8):
                p = tiles[t * 64 + y * 8 + x]
                px[tx * 8 + x, ty * 8 + y] = rgb(pal[p - first]) if first <= p < first + ncol else (0, 0, 0)
img = img.resize((img.width * zoom, img.height * zoom), Image.NEAREST)
d = ImageDraw.Draw(img)

st, _, body = get("/api/state")
snap = json.loads(body)
where = snap.get("where") or {}
print("scene", snap["scene"], "| place:", where.get("map"), "| mapsec", where.get("mapsec"), "| cell", where.get("cell"))
for m in where.get("marks", []):
    s = sections[m["s"]]
    x0, y0 = (s[0] + ox) * 8 * zoom, (s[1] + oy) * 8 * zoom
    x1, y1 = x0 + s[2] * 8 * zoom, y0 + s[3] * 8 * zoom
    col = (214, 40, 40) if m["f"] else (110, 110, 110)
    d.rectangle([x0, y0, x1 - 1, y1 - 1], outline=col, width=max(2, zoom // 2))
    d.text((x0 + 2, y1 + 1), m["n"], fill=(0, 0, 0))
    print("  mark", m)
if where.get("cell"):
    cx, cy = where["cell"]
    r = 3 * zoom
    px_, py_ = cx * 8 * zoom + 4 * zoom, cy * 8 * zoom + 4 * zoom
    d.ellipse([px_ - r, py_ - r, px_ + r, py_ + r], fill=(255, 220, 0), outline=(0, 0, 0), width=2)
img.save(out)
print("wrote", out, img.size, "payload", len(blob), "bytes", "sections", nsec, "cache-control", hd.get("Cache-Control"))
