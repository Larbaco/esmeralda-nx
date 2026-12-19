#!/usr/bin/env python3
"""The companion's QR code decodes to the address (tests/companion/state.sh, section 1).

  qr_check.py QR_TEST_BINARY

Runs qr_test --matrix for each address, draws it as a picture the way the overlay does (four modules of white all round,
6 pixels a module) and decodes it with OpenCV when that is importable. Without OpenCV it checks the matrix only and says so.
Prints one line per problem and exits 1 if there is any.
"""
import subprocess
import sys

URLS = ["http://192.0.2.7:8765/?theme=auto", "http://192.168.100.200:8774/?theme=night", "http://10.0.0.5:8766/?theme=sun",
        "http://172.16.254.253:8770/?theme=day"]


def matrix(binary, text):
    out = subprocess.run([binary, "--matrix", text], capture_output=True, text=True, check=True).stdout.splitlines()
    side = int(out[0])
    rows = out[1:]
    assert len(rows) == side and all(len(r) == side for r in rows), "a square matrix"
    return rows


def main():
    errors = []
    try:
        import cv2  # noqa: PLC0415
        import numpy as np  # noqa: PLC0415
    except ImportError:
        cv2 = None
    for url in URLS:
        rows = matrix(sys.argv[1], url)
        if cv2 is None:
            continue
        unit, quiet, side = 6, 4, len(rows)
        img = np.full(((side + 2 * quiet) * unit,) * 2, 255, dtype=np.uint8)
        for y, row in enumerate(rows):
            for x, ch in enumerate(row):
                if ch == "#":
                    img[(quiet + y) * unit:(quiet + y + 1) * unit, (quiet + x) * unit:(quiet + x + 1) * unit] = 0
        text, _points, _ = cv2.QRCodeDetector().detectAndDecode(img)
        if text != url:
            errors.append(f"{url}: decoded as {text!r}")
    for e in errors:
        print(e)
    note = "decoded by OpenCV" if cv2 else "matrix only: OpenCV is not installed, nothing decoded"
    print(("FAIL" if errors else "ok") + f": {len(URLS)} addresses, {note}, {len(errors)} problems")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
