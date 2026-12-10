#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Halve the sideways positions kept for the small and medium text faces (room for 2.4; 9 December 2026).

  aa_font_phases.py build/gen/ui_fonts.h [--check]

ui_fonts.h holds each S and M letter drawn at four sideways positions a quarter of a pixel apart. This keeps the
first and third (0 and 1/2 px) and drops the other two, from the header itself: no font is rasterised again, so
every bitmap that stays is the one already shipped, bit for bit. The renderer (gfx.c) already reads the number of
positions from the face (the L face has always had two). gen_aa_font.py's PHASES is 2 to match.
--check changes nothing and says what would be saved."""
import re, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import gen_aa_font as g
import aa_raster as ar

path = Path(sys.argv[1]); text = path.read_text()

def array(name):
    m = re.search(r"static const \w+ %s\[\d+\] = \{(.*?)\n\};" % name, text, re.S)
    return m, (m and [int(x, 0) for x in re.findall(r"-?(?:0x[0-9a-fA-F]+|\d+)", m.group(1))])

def table(name):
    m = re.search(r"static const aag_t %s\[\d+\] = \{(.*?)\n\};" % name, text, re.S)
    return m, [tuple(int(x) for x in row.split(",")) for row in re.findall(r"\{([^{}]+)\}", m.group(1))]

saved = 0
for name in ("S", "M"):
    head = re.search(r"/\* %s: .*? (\d+) glyphs x (\d+) phases, (\d+) B data[^\n]*\*/" % name, text)
    glyphs, phases = int(head.group(1)), int(head.group(2))
    if phases != 4:
        print(f"{name}: {phases} positions already"); continue
    dm, data = array(f"AF_{name}_DATA"); hm, hc = array(f"AF_{name}_HC"); tm, tab = table(f"AF_{name}_G")
    assert len(tab) == glyphs * 4
    def values(e):                                   # a glyph's alpha values, as the renderer reads them
        off, _, _, _, bw, bh = e
        if not bw * bh: return []
        if hc: return g.huff_unpack(hc, data[off:] + [0, 0], bw * bh)
        v = []
        for byte in data[off:off + (bw * bh + 1) // 2]: v += [byte >> 4, byte & 15]
        return v[:bw * bh]
    keep = [tab[i] for i in range(len(tab)) if i % 4 in (0, 2)]
    distinct = sorted({e[0] for e in keep if e[4] * e[5]})
    vals = {off: values(next(e for e in keep if e[0] == off and e[4] * e[5])) for off in distinct}
    out, newoff = bytearray(), {}
    if hc:
        newhc, packed = g.huff_pack([vals[o] for o in distinct])
        for o, b in zip(distinct, packed):
            assert g.huff_unpack(newhc, b, len(vals[o])) == vals[o]
            newoff[o] = len(out); out += b
        out += bytes(2)
    else:
        newhc = []
        for o in distinct:
            v = vals[o] + [0] * (len(vals[o]) & 1)
            newoff[o] = len(out); out += bytes(v[i] << 4 | v[i + 1] for i in range(0, len(v), 2))
    newtab = [(newoff.get(e[0], 0),) + e[1:] for e in keep]
    for old, new in zip(keep, newtab):               # every kept position reads back as the bitmap it was
        if old[4] * old[5]:
            off, n = new[0], old[4] * old[5]
            if newhc: back = g.huff_unpack(newhc, bytes(out[off:]), n)
            else:
                back = []
                for byte in out[off:off + (n + 1) // 2]: back += [byte >> 4, byte & 15]
                back = back[:n]
            assert back == vals[old[0]]
    before = len(data) + len(hc or []) + 8 * len(tab); after = len(out) + len(newhc) + 8 * len(newtab)
    saved += before - after
    print(f"{name}: {glyphs} letters, 4 positions {before} B -> 2 positions {after} B (saves {before - after})")
    # rewrite, last block first so the earlier matches stay valid
    edits = [(tm, f"static const aag_t AF_{name}_G[{len(newtab)}] = {{\n" + "\n".join(
                  "    {%d, %d, %d, %d, %d, %d}," % e for e in newtab) + "\n};")]
    if hc: edits.append((hm, ar.c_array(f"AF_{name}_HC", "uint8_t", newhc, 24)))
    edits.append((dm, ar.c_array(f"AF_{name}_DATA", "uint8_t", list(out), 24, "0x{:02x}")))
    line = head.group(0).replace("x 4 phases", "x 2 phases").replace(f"{head.group(3)} B data", f"{len(out)} B data")
    line = re.sub(r" \(Huffman; \d+ B as nibbles\)", " (Huffman)", line)
    edits.append((head, line))
    for m, new in sorted(edits, key=lambda e: -e[0].start()):
        text = text[:m.start()] + new + text[m.end():]
    font = re.search(r"static const aafont_t AF_%s = \{[^\n]*?, 2, (0|AF_%s_HC)\};" % (name, name), text)
    text = text[:font.start()] + font.group(0).replace(", 2, " + font.group(1) + "};", ", 1, " + font.group(1) + "};") + text[font.end():]
print(f"saved {saved} bytes")
if "--check" not in sys.argv and saved:
    path.write_text(text)
