#!/usr/bin/env python3
"""The applier writes what the scanner reads: every string of the pinned pret
written back as itself changes no string, and a changed string comes back as
the text that was written.

  roundtrip.py [PRET_DIR]
"""
import shutil
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools' / 'translation'))
import pretscan  # noqa: E402

pret = Path(sys.argv[1] if len(sys.argv) > 1 else ROOT / 'third_party' / 'pokeemerald')
before = pretscan.scan(pret)
pretscan.check_unique(before)
with tempfile.TemporaryDirectory() as tmp:
    work = Path(tmp)
    for e in before:
        dst = work / e.file
        if not dst.exists():
            dst.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy(pret / e.file, dst)
    # 1. identity: every string rewritten as itself
    pretscan.apply_text(work, {e.key: e.text for e in before})
    after = {e.key: e.text for e in pretscan.scan(work)}
    bad = [e.key for e in before if after.get(e.key) != e.text]
    if bad or len(after) != len(before):
        sys.exit(f'roundtrip: {len(bad)} string(s) changed by an identity write, first {bad[:3]}')
    # 2. change: a marker added to every string reads back
    pretscan.apply_text(work, {e.key: e.text + '~' for e in before})
    after = {e.key: e.text for e in pretscan.scan(work)}
    bad = [e.key for e in before if after.get(e.key) != e.text + '~']
    if bad:
        sys.exit(f'roundtrip: {len(bad)} string(s) did not read back, first {bad[:3]}')
print(f'roundtrip: {len(before)} strings written back as themselves and as changed text')
