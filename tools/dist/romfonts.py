"""Patch 0110 in reverse for D1's table and leak check, forward at boot.

The four previously blank slots have exactly the same fill as glyph zero,
including the nonzero padding in the small fonts. Check that against the
original D1 hashes. The width table immediately follows each font in ROM.
"""
import re

LATIN = re.compile(r"build/assets/graphics/fonts/latin_(\w+)\.png\.latfont$")
WIDTHS = re.compile(r"(gFont\w+LatinGlyphWidths)\[\]\s*=\s*\{([^}]+)\}")
GLYPH = 64
FIRST = 0x2f
BASES = (0xbb, 0xd5, 0xc9, 0xe3)


def original(data, stride):
    if len(data) != 512 * stride:
        raise ValueError("unexpected Latin font size")
    return data[:FIRST * stride] + data[:stride] * 4 + data[(FIRST + 4) * stride:]


def original_asset(path, data):
    return original(data, GLYPH) if LATIN.fullmatch(path) else data


def widths(text):
    for match in WIDTHS.finditer(text):
        data = bytes(map(int, re.findall(r"\d+", match[2])))
        if data[FIRST:FIRST+4] != bytes(data[i] for i in BASES):
            raise ValueError(f"{match[1]}: inconsistent patch 0110 widths")
        yield match, original(data, 1)


def width_assets(text):
    return {match[1]: data for match, data in widths(text)}
