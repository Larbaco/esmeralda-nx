#!/usr/bin/env python3
"""Finds pret's loops that wait, inside one call, for work the V-Blank
interrupt does (the DMA3 queue's drain).

On the GBA the interrupt arrives while such a loop spins; natively frames
pass only inside VBlankIntrWait, so the loop never ends unless its body waits
there (SPIN_WAIT_FOR_VBLANK / SPIN_WAIT_FOR_DMA3, include/platform/native.h).

A function "waits on the queue" when it calls a primitive that reads the
queue (FreeTempTileDataBuffersIfPossible, IsDma3ManagerBusyWithBgCopy) or,
up to DEPTH calls away, a function that does. A loop is a site when its
condition calls such a function, or it is a loop with no exit but a break
and its body calls one. A site is guarded when its text has a frame
boundary (VBlankIntrWait, SPIN_WAIT_FOR_*).

  tools/scan-vblank-loops.py [PRET_SRC_DIR]   (default build/dev/pret/src)

Prints one line per site: file:line function guarded|UNGUARDED via-chain.
Exits 1 when a site is unguarded.
"""
import os
import re
import sys

PRIMITIVES = {"FreeTempTileDataBuffersIfPossible", "IsDma3ManagerBusyWithBgCopy"}
BOUNDARIES = re.compile(r"\b(VBlankIntrWait|SPIN_WAIT_FOR_VBLANK|SPIN_WAIT_FOR_DMA3)\b")
DEPTH = 6
CALL = re.compile(r"\b([A-Za-z_]\w*)\s*\(")
KEYWORDS = {"if", "while", "for", "switch", "return", "sizeof", "do", "case"}
FUNC_HEAD = re.compile(r"^(?:static\s+)?(?:inline\s+)?[A-Za-z_][\w\s\*]*?\b([A-Za-z_]\w*)\s*\([^;]*\)\s*$")


def strip_comments(text):
    text = re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group(0).count("\n"), text, flags=re.S)
    text = re.sub(r"//[^\n]*", "", text)
    return text


def native_only(lines):
    """Blanks the lines a PLATFORM_NATIVE build does not compile."""
    out = []
    stack = []  # per #if: True while its lines are dropped
    for line in lines:
        d = line.strip()
        if re.match(r"#\s*if", d):
            drop = d.split()[0:2] == ["#ifndef", "PLATFORM_NATIVE"]
            stack.append([drop, "PLATFORM_NATIVE" in d])
            out.append("")
            continue
        if re.match(r"#\s*else", d) and stack:
            if stack[-1][1]:
                stack[-1][0] = not stack[-1][0]
            out.append("")
            continue
        if re.match(r"#\s*endif", d) and stack:
            stack.pop()
            out.append("")
            continue
        out.append("" if any(s[0] for s in stack) else line)
    return out


def functions(path):
    """(name, first line number, body text) for each top-level definition."""
    lines = native_only(strip_comments(open(path, encoding="latin-1").read()).split("\n"))
    out = []
    i = 0
    while i < len(lines) - 1:
        m = FUNC_HEAD.match(lines[i])
        if m and lines[i + 1].startswith("{"):
            start = i
            j = i + 1
            while j < len(lines) and not lines[j].startswith("}"):
                j += 1
            out.append((m.group(1), start + 1, "\n".join(lines[i + 1:j + 1])))
            i = j
        i += 1
    return out


def calls(text):
    return {c for c in CALL.findall(text) if c not in KEYWORDS}


def balanced(text, i, open_c, close_c):
    """Index just past the bracket that closes text[i] (an open_c)."""
    depth = 0
    for k in range(i, len(text)):
        if text[k] == open_c:
            depth += 1
        elif text[k] == close_c:
            depth -= 1
            if depth == 0:
                return k + 1
    return len(text)


def statement(text, i):
    """(start, end) of the statement starting at or after i."""
    while text[i].isspace():
        i += 1
    if text[i] == "{":
        return i, balanced(text, i, "{", "}")
    if text[i] == ";":
        return i, i + 1
    m = re.match(r"(if|while|for)\s*\(", text[i:])
    if m:
        cond_end = balanced(text, i + m.end() - 1, "(", ")")
        s, e = statement(text, cond_end)
        rest = re.match(r"\s*else\b", text[e:])
        if m.group(1) == "if" and rest:
            return i, statement(text, e + rest.end())[1]
        return i, e
    return i, text.index(";", i) + 1


def loops(body):
    """(offset, kind, condition, loop text) for each loop in a body."""
    for m in re.finditer(r"\b(while|for|do)\b", body):
        kind = m.group(1)
        if kind == "do":
            s, e = statement(body, m.end())
            w = re.match(r"\s*while\s*\(", body[e:])
            if not w:
                continue
            ce = balanced(body, e + w.end() - 1, "(", ")")
            yield m.start(), "do", body[e + w.end():ce - 1], body[m.start():ce]
            continue
        if kind == "while" and re.search(r"}\s*$", body[:m.start()]):
            # The tail of a do-while, handled above.
            prev = body[:m.start()].rstrip()
            k = len(prev) - 1
            depth = 0
            while k >= 0:
                if prev[k] == "}":
                    depth += 1
                elif prev[k] == "{":
                    depth -= 1
                    if depth == 0:
                        break
                k -= 1
            if re.search(r"\bdo\s*$", prev[:k]):
                continue
        p = body.index("(", m.end())
        ce = balanced(body, p, "(", ")")
        cond = body[p + 1:ce - 1]
        s, e = statement(body, ce)
        yield m.start(), kind, cond, body[m.start():e]


def main():
    src = sys.argv[1] if len(sys.argv) > 1 else "build/dev/pret/src"
    defs = {}
    for name in sorted(os.listdir(src)):
        if name.endswith(".c"):
            for fn, line, body in functions(os.path.join(src, name)):
                defs.setdefault(fn, []).append((name, line, body))

    # waits[fn] = chain of calls from fn to a primitive.
    waits = {p: [p] for p in PRIMITIVES}
    for _ in range(DEPTH):
        new = {}
        for fn, sites in defs.items():
            if fn in waits or fn in PRIMITIVES:
                continue
            for _, _, body in sites:
                hit = sorted(c for c in calls(body) if c in waits)
                if hit:
                    new[fn] = [fn] + waits[hit[0]]
                    break
        waits.update(new)

    unguarded = 0
    for fn, sites in sorted(defs.items()):
        for name, line, body in sites:
            for off, kind, cond, text in loops(body):
                in_cond = sorted(c for c in calls(cond) if c in waits)
                in_body = sorted(c for c in calls(text) if c in waits)
                counted = kind == "for" and not cond.strip().startswith(";;")
                if not in_cond and (counted or not in_body):
                    continue
                via = (in_cond or in_body)[0]
                guarded = bool(BOUNDARIES.search(text))
                unguarded += not guarded
                print(f"{name}:{line + body[:off].count(chr(10))} {fn} "
                      f"{'guarded' if guarded else 'UNGUARDED'} {' > '.join(waits[via])}")
    return 1 if unguarded else 0


if __name__ == "__main__":
    sys.exit(main())
