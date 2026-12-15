"""Create a disposable PokéNav test fixture from a replay's GBA save."""
from pathlib import Path
import runpy
import struct
import sys

layout = runpy.run_path(str(Path(__file__).resolve().parents[2] / "tools/save-facts.py"))
image = bytearray(Path(sys.argv[1]).read_bytes())
sector_size = layout["SECTOR"]
flag = 0x862  # FLAG_SYS_POKENAV_GET
block, offset = divmod(layout["FLAGS"] + flag // 8, layout["DATA"])
changed = 0
for slot in range(2):
    sectors, _ = layout["read_slot"](image, slot)
    if sectors is None:
        continue
    for i in range(layout["SECTORS_PER_SLOT"]):
        start = (slot * layout["SECTORS_PER_SLOT"] + i) * sector_size
        sid = struct.unpack_from("<H", image, start + 0xFF4)[0]
        if sid == block + 1:
            image[start + offset] |= 1 << (flag % 8)
            check = layout["checksum"](image[start:start + layout["SIZES"][sid]])
            struct.pack_into("<H", image, start + 0xFF6, check)
            changed += 1
    assert layout["read_slot"](image, slot)[0] is not None
assert changed
with open(sys.argv[2], "xb") as fixture:
    fixture.write(image)
