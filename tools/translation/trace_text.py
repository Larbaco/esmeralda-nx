"""gdb script: logs every string the game prints during a run.

  gdb -batch -ex 'source tools/translation/trace_text.py' -ex 'run' \
      --args build/ptbr/esmeralda --headless --replay tests/translation/slice.replay ...
  (tools/translation/trace-text.sh wraps it)

At StringExpandPlaceholders, BattleStringExpandPlaceholdersToDisplayedString
and AddTextPrinter it writes `KIND<TAB>symbol+offset<TAB>decoded text` to
$TRACE_TEXT_OUT. The symbol of a source string is its pret label (a .string
label, a `static const u8 sText_...`), which is the catalog key, so the log
says which strings a route shows; the decoded text says what they looked like
(placeholders expanded). tools/translation/trace-report.py compares the two
with a catalog.
"""
import os
import re
import gdb

OUT = open(os.environ.get('TRACE_TEXT_OUT', '/tmp/trace-text.log'), 'w')
CHARMAP = os.environ.get('TRACE_TEXT_CHARMAP', 'third_party/pokeemerald/charmap.txt')
CODE = {}
for line in open(CHARMAP, encoding='utf-8'):
    m = re.match(r"'(\\?.)'\s*=\s*([0-9A-F]{2})\s*$", line.strip())
    if m:
        CODE.setdefault(int(m.group(2), 16), m.group(1).lstrip('\\'))
    elif line.startswith('@ Hiragana'):
        break
SPECIAL = {0xFE: '\\n', 0xFA: '\\l', 0xFB: '\\p'}


def decode(addr, limit=700):
    mem = gdb.selected_inferior()
    out, i = '', 0
    try:
        data = bytes(mem.read_memory(addr, limit))
    except gdb.MemoryError:
        data = bytes(mem.read_memory(addr, 64))
    while i < len(data):
        b = data[i]
        if b == 0xFF:
            break
        if b == 0xFC:      # control code with arguments
            ln = {1: 2, 2: 2, 3: 2, 4: 4, 5: 2, 6: 2, 7: 1, 8: 2, 9: 1, 10: 1, 11: 3, 12: 2,
                  13: 2, 14: 2, 15: 1, 16: 3, 17: 2, 18: 2, 19: 2, 20: 2, 21: 1, 22: 1, 23: 1, 24: 1}.get(
                      data[i + 1] if i + 1 < len(data) else 0, 2)
            out += '{C%d}' % (data[i + 1] if i + 1 < len(data) else 0)
            i += ln
            continue
        if b == 0xFD:
            out += '{V%d}' % (data[i + 1] if i + 1 < len(data) else 0)
            i += 2
            continue
        out += SPECIAL.get(b, CODE.get(b, '<%02X>' % b))
        i += 1
    return out


def sym(addr):
    try:
        s = gdb.execute('info symbol 0x%x' % addr, to_string=True).strip()
    except gdb.error:
        return '?'
    m = re.match(r'(\S+?)(?: \+ (\d+))? in section', s)
    if not m:
        return s.split(' in ')[0]
    # GDB can select D3's private backing storage over the game alias.
    name = m.group(1).removesuffix('__rom')
    return name + ('+' + m.group(2) if m.group(2) else '')


class Tap(gdb.Breakpoint):
    def __init__(self, func, kind, getter):
        super().__init__(func, internal=True)
        self.kind, self.getter = kind, getter

    def stop(self):
        try:
            p = self.getter()
            if p:
                OUT.write('%s\t%s\t%s\n' % (self.kind, sym(p), decode(p)))
                OUT.flush()
        except Exception as e:      # a trace must not stop the game
            OUT.write('ERR\t%s\t%s\n' % (self.kind, e))
        return False


def reg(name):
    return int(gdb.parse_and_eval('$' + name).cast(gdb.lookup_type('unsigned long')))


def deref_ptr(addr):
    return int(gdb.parse_and_eval('*(unsigned long *)0x%x' % addr))


Tap('StringExpandPlaceholders', 'expand', lambda: reg('rsi'))
Tap('BattleStringExpandPlaceholdersToDisplayedString', 'battle', lambda: reg('rdi'))
Tap('AddTextPrinter', 'print', lambda: deref_ptr(reg('rdi')))
