"""Check that every 4-byte operand of the offset-read script languages is
emitted the way its C interpreter reads it.

D1 (docs/DECISIONS.md): a pointer inside bytecode is stored slot-relative
(`slotptr X`, read with T1_READ_PTR/T2_READ_PTR, i.e. ReadSlotPtr), and a
4-byte value stays `.4byte X` (read with T1_READ_32/T2_READ_32). A mismatch
makes the interpreter read a garbage pointer or value, so it is a build
error.

For each language below the script reads the macro file (asm/macros/*.inc:
each macro's opcode and the byte offset of every operand) and the C
interpreter (the command table maps each opcode to a function; the function
reads operands at fixed offsets from the instruction pointer). Every 4-byte
read in C must meet a 4-byte operand of the same kind in the macro.

Usage: python3 -I check_bytecode_operands.py <pret dir>
       python3 -I check_bytecode_operands.py --self-test
"""

import os
import re
import sys

# (name, macro file, C file, command table, instruction pointer, strict).
# Not strict: most contest AI commands first run a get_* command, which moves
# the instruction pointer, so their read offsets are not the macro's; only a
# read that meets an operand of the other kind is reported there. Every
# 4-byte contest AI operand is a jump target.
LANGUAGES = (
    ("battle script", "asm/macros/battle_script.inc", "src/battle_script_commands.c",
     "gBattleScriptingCommandsTable", "gBattlescriptCurrInstr", True),
    ("battle AI", "asm/macros/battle_ai_script.inc", "src/battle_ai_script_commands.c",
     "sBattleAICmdTable", "gAIScriptPtr", True),
    ("contest AI", "asm/macros/contest_ai_script.inc", "src/contest_ai.c",
     "sContestAICmdTable", "gAIScriptPtr", False),
)

SIZES = {".byte": 1, ".2byte": 2, ".hword": 2, ".4byte": 4, "slotptr": 4}
MACRO_START = re.compile(r"^\s*\.macro\s+(\w+)")
MACRO_END = re.compile(r"^\s*\.endm\b")
DIRECTIVE = re.compile(r"^\s*(\.byte|\.2byte|\.hword|\.4byte|slotptr)\s+(.*)$")


def strip_comment(line):
    return line.split("@", 1)[0] if '"' not in line else line


def parse_macros(text):
    """{macro: (opcode token, [(offset, size, kind)])} for macros whose
    directives are all plain .byte/.2byte/.4byte/slotptr lines (kind is
    'value' or 'pointer'); others (conditionals, nested macros) map to None."""
    macros = {}
    name = None
    for raw in text.splitlines():
        line = strip_comment(raw)
        start = MACRO_START.match(line)
        if start:
            name, fields, opcode, plain = start.group(1), [], None, True
            offset = 0
            continue
        if name is None:
            continue
        if MACRO_END.match(line):
            macros[name] = (opcode, fields) if plain and opcode is not None else None
            name = None
            continue
        if not line.strip():
            continue
        directive = DIRECTIVE.match(line)
        if not directive:
            plain = False
            continue
        kind, operands = directive.group(1), [o.strip() for o in directive.group(2).split(",")]
        for operand in operands:
            if opcode is None:
                opcode = operand
            else:
                fields.append((offset, SIZES[kind], "pointer" if kind == "slotptr" else "value"))
            offset += SIZES[kind]
    return macros


def parse_table(text, table):
    """{opcode token: function} from `table[] = { ... };`."""
    match = re.search(r"\b%s\s*\[\s*\]\s*\)?\s*(?:\([^)]*\)\s*)?=\s*\{(.*?)\};" % re.escape(table), text, re.S)
    if not match:
        raise SystemExit("table %s not found" % table)
    body = re.sub(r"//[^\n]*", "", match.group(1))
    entries = {}
    index = 0
    for item in [i.strip() for i in body.split(",") if i.strip()]:
        designated = re.match(r"\[\s*(\w+)\s*\]\s*=\s*(\w+)", item)
        if designated:
            entries[designated.group(1)] = designated.group(2)
        else:
            entries["0x%x" % index] = item
            index += 1
    return entries


def function_reads(text, function, pointer):
    """[(offset, kind)] of the 4-byte reads at a fixed offset in function."""
    match = re.search(r"\n(?:static\s+)?void\s+%s\s*\(\s*void\s*\)\s*\{" % re.escape(function), text)
    if not match:
        return None
    depth, i = 1, match.end()
    while depth:
        depth += {"{": 1, "}": -1}.get(text[i], 0)
        i += 1
    body = text[match.end():i]
    reads = []
    read = re.compile(r"\b(T[12]_READ_PTR|T[12]_READ_32)\s*\(\s*%s\s*\+\s*(\w+)\s*\)" % re.escape(pointer))
    for macro, offset in read.findall(body):
        reads.append((int(offset, 0), "pointer" if macro.endswith("PTR") else "value"))
    return reads


def normalise_opcode(token):
    return "0x%x" % int(token, 0) if re.match(r"^(0x[0-9a-fA-F]+|\d+)$", token) else token


def check_language(macros, table, c_text, pointer, strict=True):
    problems = []
    for macro, parsed in sorted(macros.items()):
        if parsed is None:
            continue
        opcode, fields = parsed
        function = table.get(normalise_opcode(opcode))
        if function is None:
            continue
        reads = function_reads(c_text, function, pointer)
        if reads is None:
            continue
        emitted = {offset: kind for offset, size, kind in fields if size == 4}
        for offset, kind in reads:
            if offset not in emitted:
                if not strict:
                    continue
                problems.append("%s (%s): C reads a 4-byte %s at +%d, the macro has no 4-byte operand there"
                                % (macro, function, kind, offset))
            elif emitted[offset] != kind:
                problems.append("%s (%s): C reads a %s at +%d, the macro emits a %s"
                                % (macro, function, kind, offset, emitted[offset]))
    return problems


SELF_TEST_MACROS = """
	.macro jumpifbyte ifflag:req, val:req, byte:req, ptr:req
	.byte B_SCR_OP_JUMPIFBYTE
	.byte \\ifflag
	slotptr \\val
	.byte \\byte
	slotptr \\ptr
	.endm
	.macro orword ptr:req, word:req
	.byte B_SCR_OP_ORWORD
	slotptr \\ptr
	slotptr \\word @ wrong: a value
	.endm
"""
SELF_TEST_C = """
const void (*const gT[])(void) = {
    [B_SCR_OP_JUMPIFBYTE] = Cmd_jumpifbyte, // c
    [B_SCR_OP_ORWORD] = Cmd_orword,
};
static void Cmd_jumpifbyte(void)
{
    const u8 *memByte = T2_READ_PTR(gI + 2);
    const u8 *jumpPtr = T2_READ_PTR(gI + 7);
}
static void Cmd_orword(void)
{
    u32 *x = T2_READ_PTR(gI + 1);
    u32 v = T2_READ_32(gI + 5);
}
"""


def self_test():
    problems = check_language(parse_macros(SELF_TEST_MACROS), parse_table(SELF_TEST_C, "gT"), SELF_TEST_C, "gI")
    expected = ["orword (Cmd_orword): C reads a value at +5, the macro emits a pointer"]
    if problems != expected:
        sys.stderr.write("check_bytecode_operands self-test failed:\n  expected %r\n  got      %r\n" % (expected, problems))
        return 1
    return 0


def main(argv):
    if argv[1:] == ["--self-test"]:
        return self_test()
    if len(argv) != 2:
        sys.stderr.write(__doc__)
        return 2
    root = argv[1]
    failures = 0
    for name, macro_file, c_file, table, pointer, strict in LANGUAGES:
        with open(os.path.join(root, macro_file)) as f:
            macros = parse_macros(f.read())
        with open(os.path.join(root, c_file)) as f:
            c_text = f.read()
        problems = check_language(macros, parse_table(c_text, table), c_text, pointer, strict)
        checked = sum(1 for m in macros.values() if m is not None)
        for problem in problems:
            sys.stderr.write("%s: %s\n" % (name, problem))
        print("%s: %d macros checked, %d problems" % (name, checked, len(problems)))
        failures += len(problems)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
