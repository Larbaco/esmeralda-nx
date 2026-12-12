#!/usr/bin/env bash
# Counts what in pret/pokeemerald must change for a native 64-bit build.
# Usage: tools/port-inventory.sh <pokeemerald checkout>
set -euo pipefail
R=${1:?pokeemerald checkout}; cd "$R"
c() { printf '%-58s %s\n' "$1" "$2"; }
c "C files in src/"                        "$(ls src/*.c | wc -l)"
c "C lines in src/"                        "$(cat src/*.c | wc -l)"
c "asm sources (.s) outside tools/"        "$(find . -name '*.s' -not -path './tools/*' -not -path './build/*' | wc -l)"
c "  of which data/*.s (data tables in asm)" "$(find data -name '*.s' | wc -l)"
c "  of which asm/ + libagbsyscall (code)" "$(find asm libagbsyscall -name '*.s' 2>/dev/null | wc -l)"
c "NAKED / inline asm sites in src/"       "$(grep -cE 'NAKED|asm\(|__asm__' src/*.c | awk -F: '{s+=$2} END{print s}')"
c "NONMATCHING blocks in src/"             "$(grep -c '#ifdef NONMATCHING\|#ifndef NONMATCHING' src/*.c | awk -F: '{s+=$2} END{print s}')"
c "(u32) casts of pointers (heuristic)"    "$(grep -oE '\(u32\)\s*&|\(u32\)\s*[a-zA-Z_]*[Pp]tr|\(u32\)\s*g[A-Z]' src/*.c | wc -l)"
c "REG_ / REG_ADDR uses in src/"           "$(grep -oE '\bREG_[A-Z0-9_]+' src/*.c | wc -l)"
c "hardcoded GBA addresses in src/"        "$(grep -oE '0x0[2-7]0[0-9A-Fa-f]{5}\b' src/*.c | wc -l)"
c "DMA macro uses (Dma*/DmaFill/DmaCopy)"  "$(grep -oE '\bDma(Copy|Fill|Set|Clear)[0-9A-Za-z]*\(' src/*.c | wc -l)"
c "HBlank callback setters"               "$(grep -oE 'SetHBlankCallback\(' src/*.c | wc -l)"
c "files using ScanlineEffect"             "$(grep -l 'ScanlineEffect' src/*.c | wc -l)"
c "BIOS SWI wrappers used (distinct)"      "$(grep -ohE '\b(CpuSet|CpuFastSet|LZ77UnComp(Wram|Vram)|RLUnComp(Wram|Vram)|Div|Mod|Sqrt|ArcTan2|BgAffineSet|ObjAffineSet|SoftReset|RegisterRamReset|VBlankIntrWait|MultiBoot)\(' src/*.c | sort -u | wc -l)"
c "m4a asm (sound mixer) files"           "$(ls src/m4a_1.s asm/m4a*.s 2>/dev/null | wc -l)"
c "INCBIN uses (assets pulled into C)"     "$(grep -oE 'INCBIN_[US][0-9]+\(' src/*.c src/data/*.h src/data/**/*.h 2>/dev/null | wc -l)"
c "EWRAM_DATA / IWRAM_DATA declarations"  "$(grep -oE '\b(EWRAM|IWRAM)_DATA\b' src/*.c | wc -l)"
