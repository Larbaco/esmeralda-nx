"""Create a disposable PokéNav test fixture from a replay's GBA save."""
from pathlib import Path
import runpy
import sys

layout = runpy.run_path(str(Path(__file__).resolve().parents[2] / "tools/save-facts.py"))
Slot, valid_slots = layout["Slot"], layout["valid_slots"]
flag = 0x862  # FLAG_SYS_POKENAV_GET
image = bytearray(Path(sys.argv[1]).read_bytes())
slots = valid_slots(image)
assert slots
for _, slot in slots:
    s = Slot(image, slot)
    image[s.at(layout["FLAGS"] + flag // 8)] |= 1 << (flag % 8)
    s.done()
with open(sys.argv[2], "xb") as fixture:
    fixture.write(image)
