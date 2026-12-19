#!/usr/bin/env python3
"""The QR code the overlay draws (tests/companion/qr_overlay_test.c) is where it should be, readable, and gone when not wanted.

  qr_overlay_check.py OUT_DIR

overlay-720p.bmp: 1280x720 with the game picture 960 wide in the middle, 6 pixel modules; overlay-host.bmp: 284x160,
1 pixel modules; overlay-hidden.bmp: nothing drawn. Without OpenCV only the geometry is checked. Exits 1 on a problem.
"""
import struct
import sys
from pathlib import Path

URL = "http://192.0.2.7:8765/?theme=auto"


def bmp(path):
    data = Path(path).read_bytes()
    offset, = struct.unpack_from("<I", data, 10)
    w, h, _planes, bpp = struct.unpack_from("<iiHH", data, 18)
    assert bpp == 32, bpp
    rows = []
    for y in range(abs(h)):
        row = data[offset + 4 * w * y:offset + 4 * w * (y + 1)]
        rows.append([(row[4 * x + 2], row[4 * x + 1], row[4 * x]) for x in range(w)])
    return (rows[::-1] if h > 0 else rows), w, abs(h)


def white_box(rows, w, h):
    xs = [x for y in range(h) for x in range(w) if rows[y][x] in ((255, 255, 255), (0, 0, 0))]
    ys = [y for y in range(h) for x in range(w) if rows[y][x] in ((255, 255, 255), (0, 0, 0))]
    return (min(xs), min(ys), max(xs), max(ys)) if xs else None


def main():
    out, errors = Path(sys.argv[1]), []
    rows, w, h = bmp(out / "overlay-720p.bmp")
    box = white_box(rows, w, h)
    # 29 modules + 4 quiet each side = 37 modules of 6 pixels = 222, at the right of the 960-wide picture, centred up and down
    if box != (160 + 960 - 222 - 12, (720 - 222) // 2, 160 + 960 - 12 - 1, (720 - 222) // 2 + 221):
        errors.append(f"720p: the box is {box}")
    rows_h, wh, hh = bmp(out / "overlay-host.bmp")
    box_h = white_box(rows_h, wh, hh)
    if box_h != (284 - 37 - 2, (160 - 37) // 2, 284 - 2 - 1, (160 - 37) // 2 + 36):
        errors.append(f"host: the box is {box_h}")
    hidden, wh2, hh2 = bmp(out / "overlay-hidden.bmp")
    if white_box(hidden, wh2, hh2) is not None:
        errors.append("hidden: something is drawn when nothing is wanted")
    try:
        import cv2  # noqa: PLC0415
    except ImportError:
        cv2 = None
    if cv2 is not None:
        for name in ("overlay-720p.bmp", "overlay-host.bmp"):
            img = cv2.imread(str(out / name))
            if name.endswith("host.bmp"):
                img = cv2.resize(img, None, fx=4, fy=4, interpolation=cv2.INTER_NEAREST)  # the window's 4x
            text, _p, _ = cv2.QRCodeDetector().detectAndDecode(img)
            if text != URL:
                errors.append(f"{name}: decoded as {text!r}")
    for e in errors:
        print(e)
    print(("FAIL" if errors else "ok") + f": the overlay's code is placed as designed and {'decodes' if cv2 else 'was not decoded (no OpenCV)'}, {len(errors)} problems")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
