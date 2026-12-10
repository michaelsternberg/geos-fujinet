#!/usr/bin/env python3
"""The apps' fonts: GEOS's system font (BSW 9, from geos-atari's kernal) with a language's GEOS-1 letters and
signs (server/geosnet/charset.py) as codes 128-158, drawn from the system font's own letters; one a language, as
the records of a GEOS data file, "FujiNet Fonts" (Headlines and Weather load their language's with LoadCharSet).

    mkfont.py BSWFONT.S OUT.cvt                 "FujiNet Fonts", a record a language (regional.LANGS's order)
    mkfont.py BSWFONT.S --show [CHARS]          glyphs as text, to look at (default: all languages' letters)

The system font is 9 lines: capitals in lines 0-6, small letters 2-6, the baseline 6, descenders 7-8. Small letters
get their accent in lines 0-1. Capitals have no room above them: they lose a line (one that repeats the line
next to it) to sit in lines 1-6 under a one-line accent. Ogonek and cedilla go below the baseline. A few (l with
stroke, sharp s, ligatures, the signs) are drawn here. The font is made at build time, so no copy of the system
font is kept in this repository.
"""
import argparse
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "server"))
from geosnet.charset import SETS  # noqa: E402
from geosnet.regional import LANGS  # noqa: E402

H = 9


def load_bsw(path):
    """The standard (not Wheels' or gateway's) BSW font from bswfont.s: {char: rows of '#' and '.'}, baseline."""
    src = open(path).read()
    part = src.split(".else", 1)[1].split(".endif", 1)[0]
    data = bytes(int(x, 16) for x in re.findall(r"\$([0-9a-fA-F]{2})", part))
    baseline, width, height = data[0], data[1] | data[2] << 8, data[3]
    idx, dat = data[4] | data[5] << 8, data[6] | data[7] << 8
    assert height == H, height
    ix = [data[idx + 2 * i] | data[idx + 2 * i + 1] << 8 for i in range((dat - idx) // 2)]
    glyphs = {}
    for code in range(32, 128):
        x0, x1 = ix[code - 32], ix[code - 31]
        rows = []
        for r in range(H):
            row = data[dat + r * width:dat + (r + 1) * width]
            rows.append("".join("#" if row[x // 8] >> (7 - x % 8) & 1 else "." for x in range(x0, x1)))
        glyphs[chr(code)] = rows
    return glyphs, baseline


# --- drawing on glyphs: lists of row strings, all the same width

def width(g):
    return len(g[0])


def setpx(g, r, c):
    g[r] = g[r][:c] + "#" + g[r][c + 1:]


def widen(g, left=0, right=0):
    return ["." * left + row + "." * right for row in g]


def body(g, rows):
    """The columns with ink in these rows: (first, last)."""
    cols = [c for c in range(width(g)) if any(g[r][c] == "#" for r in rows)]
    return (min(cols), max(cols)) if cols else (1, width(g) - 1)


def put(g, pixels):
    """Set pixels [(row, col)], widening the glyph where they fall outside it."""
    left = max(0, -min(c for _, c in pixels))
    right = max(0, max(c for _, c in pixels) - (width(g) - 1))
    if left or right:
        g = widen(g, left, right)
    for r, c in pixels:
        setpx(g, r, c + left)
    return g


def squeeze(g):
    """A capital in lines 1-6 instead of 0-6: drop a line that repeats its neighbour (nearest the middle)."""
    for r in (3, 4, 2, 5, 1):
        if g[r] == g[r + 1]:
            break
    else:
        r = 1
    rows = g[:7]
    del rows[r]
    return ["." * width(g)] + rows + g[7:]


SMALL = {   # accents over small letters, lines 0-1, around the centre column c (c2: the right one of two)
    "acute": lambda c, c2: [(0, c2 + 1), (1, c2)],
    "grave": lambda c, c2: [(0, c - 1), (1, c)],
    "circumflex": lambda c, c2: [(0, c), (1, c - 1), (1, c + 1)] if c == c2 else
    [(0, c), (0, c2), (1, c - 1), (1, c2 + 1)],
    "caron": lambda c, c2: [(0, c - 1), (0, c + 1), (1, c)] if c == c2 else
    [(0, c - 1), (0, c2 + 1), (1, c), (1, c2)],
    "diaeresis": lambda c, c2: [(0, c - 1), (0, c2 + 1)],
    "ring": lambda c, c2: [(0, c), (0, c + 1), (1, c), (1, c + 1)],
    "dot": lambda c, c2: [(0, c)],
    "tilde": lambda c, c2: [(0, c), (0, c + 2), (1, c - 1), (1, c + 1)],
}
CAPITAL = {  # one line (0) over capitals
    "acute": lambda c, c2: [(0, c2 + 1)],
    "grave": lambda c, c2: [(0, c - 1)],
    "circumflex": lambda c, c2: [(0, c - 1), (0, c), (0, c2 + 1)] if c != c2 else [(0, c - 1), (0, c), (0, c + 1)],
    "caron": lambda c, c2: [(0, c - 1), (0, c2 + 1)],
    "diaeresis": lambda c, c2: [(0, c - 1), (0, c2 + 1)] if c != c2 else [(0, c - 2), (0, c + 2)],
    "ring": lambda c, c2: [(0, c), (0, c2)] if c != c2 else [(0, c)],
    "dot": lambda c, c2: [(0, c)],
    "tilde": lambda c, c2: [(0, c - 1), (0, c2 + 1)],
}

DECOMPOSE = {
    "́": "acute", "̀": "grave", "̂": "circumflex", "̌": "caron", "̈": "diaeresis",
    "̊": "ring", "̇": "dot", "̃": "tilde", "̨": "ogonek", "̧": "cedilla",
}

HAND = {    # drawn here: 9 lines each, the first column empty as in the system font
    "ł": [".#..", ".#..", ".#..", ".##.", "##..", ".#..", ".#..", "....", "...."],
    "Ł": [".#....", ".#....", ".#....", ".##...", "##....", ".#....", ".#####", "......", "......"],
    "ß": [".##..", "#..#.", "#..#.", "#.#..", "#..#.", "#..#.", "#.#..", ".....", "....."],
    "°": ["..#.", ".#.#", "..#.", "....", "....", "....", "....", "....", "...."],
    "€": ["...###", "..#...", ".####.", "..#...", ".####.", "..#...", "...###", "......", "......"],
    "£": ["...##.", "..#..#", "..#...", ".###..", "..#...", "..#...", ".#####", "......", "......"],
    "«": ["......", "......", "......", "..#.#.", ".#.#..", "..#.#.", "......", "......", "......"],
    "»": ["......", "......", "......", ".#.#..", "..#.#.", ".#.#..", "......", "......", "......"],
    "§": ["..##.", ".#...", "..#..", ".#.#.", "..#..", "...#.", ".##..", ".....", "....."],
}
HAND["ß"] = ["." + row for row in HAND["ß"]]


def compose(ch, glyphs):
    import unicodedata
    if ch in HAND:
        return HAND[ch]
    if ch in "æœÆŒ":
        a, e = {"æ": ("a", "e"), "œ": ("o", "e"), "Æ": ("A", "E"), "Œ": ("O", "E")}[ch]
        ga, ge = glyphs[a], glyphs[e]
        return [ra + re_[2:] for ra, re_ in zip(ga, ge)]
    if ch in "¿¡":
        g = glyphs["?" if ch == "¿" else "!"]
        flipped = list(reversed(g[:7]))
        return ["." * width(g)] * 2 + flipped
    if ch in "ďť":           # the caron as an apostrophe beside the ascender
        g = widen(glyphs[{"ď": "d", "ť": "t"}[ch]], 0, 2)
        setpx(g, 0, width(g) - 1)
        setpx(g, 1, width(g) - 1)
        return g
    d = unicodedata.normalize("NFD", ch)
    base, marks = d[0], [DECOMPOSE[m] for m in d[1:]]
    g = list(glyphs[base])
    capital = base.isupper()
    if base == "i":          # dotless
        g = ["." * width(g)] * 2 + g[2:]
    for m in marks:
        if m == "ogonek":
            first, last = body(g, range(2, 7))
            g = put(g, [(7, last - 1), (8, last)])
        elif m == "cedilla":
            first, last = body(g, range(2, 7))
            c = (first + last) // 2
            g = put(g, [(7, c), (8, c - 1)])
        elif capital:
            g = squeeze(g)
            first, last = body(g, range(1, 7))
            g = put(g, CAPITAL[m]((first + last) // 2, (first + last + 1) // 2))
        else:
            first, last = body(g, range(2, 7))
            g = put(g, SMALL[m]((first + last) // 2, (first + last + 1) // 2))
    return g


def build(glyphs, baseline, extra):
    """A font's bytes, as LoadCharSet takes it: codes 32-127 the system font's, 128 on the extra characters."""
    chars = [glyphs[chr(c)] for c in range(32, 128)] + [compose(ch, glyphs) for ch in extra]
    xs = [0]
    for g in chars:
        xs.append(xs[-1] + width(g))
    setw = (xs[-1] + 7) // 8
    idx = 8
    dat = idx + 2 * len(xs)
    out = bytearray([baseline, setw & 255, setw >> 8, H, idx & 255, idx >> 8, dat & 255, dat >> 8])
    for x in xs:
        out += bytes([x & 255, x >> 8])
    for r in range(H):
        bits = "".join(g[r] for g in chars).ljust(setw * 8, ".")
        out += bytes(int(bits[i:i + 8].replace("#", "1").replace(".", "0"), 2) for i in range(0, len(bits), 8))
    return bytes(out)


ICON = [   # 24x21: "Aa" on a page
    "########################", "#......................#", "#......................#",
    "#......##..............#", "#.....#..#.............#", "#....#....#............#",
    "#....#....#....###.....#", "#....######...#...#....#", "#....#....#.......#....#",
    "#....#....#....####....#", "#....#....#...#...#....#", "#....#....#...#..##....#",
    "#....#....#....##.#....#", "#......................#", "#..#.#.#.#.#.#.#.#.#...#",
    "#......................#", "#..##..#.#..#.#.#.#....#", "#......................#",
    "#......................#", "#......................#", "########################",
]


def cvt(records, name="FujiNet Fonts", klass="FujiNet Font", info=""):
    """A VLIR GEOS data file (APPL_DATA) in convert format: a record each."""
    entry = bytearray(254)
    entry[0] = 0x83                                     # USR, closed
    entry[3:19] = name.encode().ljust(16, b"\xa0")
    entry[21] = 1                                       # VLIR
    entry[22] = 7                                       # APPL_DATA
    entry[23:28] = bytes([26, 11, 7, 12, 0])
    entry[30:58] = b"PRG formatted GEOS file V1.0"
    header = bytearray(254)                             # the header block from its third byte
    header[0:3] = bytes([3, 21, 0x80 | 63])
    for r, row in enumerate(ICON):
        for b in range(3):
            header[3 + r * 3 + b] = int(row[b * 8:b * 8 + 8].replace("#", "1").replace(".", "0"), 2)
    header[66:69] = bytes([0x83, 7, 1])
    header[0x4b:0x4b + 17] = klass.encode().ljust(12)[:12] + b"V1.0\0"
    header[0x5f:0x5f + 26] = b"geos-atari FujiNet edition"
    info = info.encode()[:95]                          # 96 bytes with its 0
    header[0x9e:0x9e + len(info)] = info
    recs = bytearray(254)
    body = bytearray()
    for i, data in enumerate(records):
        n = (len(data) + 253) // 254
        recs[2 * i:2 * i + 2] = bytes([n, len(data) - (n - 1) * 254 + 1])
        body += data.ljust(n * 254, b"\0")
    size = 2 + len(body) // 254
    entry[28:30] = bytes([size & 255, size >> 8])
    return bytes(entry + header + recs + body)


def show(glyphs, which):
    gs = [(ch, compose(ch, glyphs)) for ch in which]
    for i in range(0, len(gs), 12):
        part = gs[i:i + 12]
        print("   ".join(ch.ljust(width(g)) for ch, g in part))
        for r in range(H):
            print("   ".join(g[r] for _, g in part))
        print()


def main():
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    p.add_argument("bswfont")
    p.add_argument("out", nargs="?")
    p.add_argument("--show", nargs="?", const="", help="print these glyphs (default: all the sets' letters)")
    p.add_argument("--widths", help="write the fonts' widths as JSON instead (FujiNet Books' server, sysfont.json)")
    a = p.parse_args()
    glyphs, baseline = load_bsw(a.bswfont)
    if a.widths:
        with open(a.widths, "w") as f:
            json.dump({"font": "GEOS's system font (BSW) and FujiNet Fonts' letters (tools/mkfont.py --widths)",
                       "height": H, "baseline": baseline,
                       "ascii": [width(glyphs[chr(c)]) for c in range(32, 128)],
                       "sets": {lang: [width(compose(ch, glyphs)) for ch in SETS[lang]] for lang in LANGS}},
                      f, ensure_ascii=False, indent=0)
            f.write("\n")
        return
    if a.show is not None:
        show(glyphs, a.show or "".join(dict.fromkeys("".join(SETS.values()))))
        return
    fonts = [build(glyphs, baseline, SETS[lang]) for lang in LANGS]
    info = "Headlines' and Weather's letters with accents: a font for each language (" + " ".join(LANGS) + ")."
    data = cvt(fonts, info=info)
    open(a.out, "wb").write(data)
    print(f"{a.out}: {len(fonts)} fonts, " + ", ".join(f"{lang} {len(f)}" for lang, f in zip(LANGS, fonts))
          + f" bytes; {len(data) // 254} blocks")


if __name__ == "__main__":
    main()
