"""For each native screenshot, the mGBA frame that matches it best.

The native build runs no lag frames (game code takes no emulated time), so
native frame N shows what mGBA shows at N+k, with k growing at each scene
load (tools/oracle/README.md). This finds k per frame instead of assuming it.

Usage: python3 -I match_frames.py NATIVE_DIR MGBA_DIR
  NATIVE_DIR holds <N>.png (native frame N), MGBA_DIR <M>.png (mGBA frame M).
Prints, per native frame: the best mGBA frame, k = M - N, and the number of
differing pixels (0 = identical). Exits 1 if a frame has no exact match.
"""
import os
import sys

from PIL import Image, ImageChops


def frames(directory):
    out = {}
    for name in os.listdir(directory):
        stem, ext = os.path.splitext(name)
        if ext == ".png" and stem.isdigit():
            out[int(stem)] = os.path.join(directory, name)
    return out


def differing_pixels(a, b):
    r, g, b2 = ImageChops.difference(a, b).split()
    return a.width * a.height - ImageChops.lighter(ImageChops.lighter(r, g), b2).histogram()[0]


def main(argv):
    if len(argv) != 3:
        sys.stderr.write(__doc__)
        return 2
    native, mgba = frames(argv[1]), frames(argv[2])
    images = {m: Image.open(path).convert("RGB") for m, path in mgba.items()}
    inexact = 0
    for n in sorted(native):
        image = Image.open(native[n]).convert("RGB")
        best = min(images, key=lambda m: (differing_pixels(image, images[m]), abs(m - n)))
        diff = differing_pixels(image, images[best])
        inexact += diff != 0
        print("native %5d  mgba %5d  k %+4d  differing %5d" % (n, best, best - n, diff))
    return 1 if inexact else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
