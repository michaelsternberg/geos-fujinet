#!/usr/bin/env python3
"""The Books app's reading font: a proportional X11 bitmap font (Adobe's New Century Schoolbook, 10 pixels) as a
GEOS font, and its widths for the server, which lays out the pages (server/geosnet/books.py) so that its lines are
the ones the app draws.

    mkbookfont.py /usr/share/fonts/X11/75dpi/ncenR10.pcf.gz bookfont apps/books/bookfont.h server/geosnet/bookfont.json

Codes 32-126 are ASCII; 128 on are BOOK_CHARS (below), the typography and letters English books use (the Unicode
font has them: ncenR10.pcf.gz is iso10646-1). A GEOS font has at most codes 32-158 (server/geosnet/charset.py).
Each character is its advance wide, its glyph placed at its left bearing and clipped to that cell (GEOS has no
bearings or kerning): the serifs of b h p t v w y J that reach a pixel into the previous letter lose that pixel,
which looks as the font does (widening those letters instead loosened the spacing visibly). The font's height is
the ASCII's tallest and deepest: accents that rise above it are clipped (É's).

A GEOS font (mkfixfont.py's layout): a header (the baseline row; the bitstream's bytes a row; the height; the
index's and the bitstream's offsets), the index (a word a character, 32 to the last + 1: its first pixel column),
then the bitstream, a row at a time.

The X11 Adobe fonts' notice (xfonts-75dpi): "Permission to use, copy, modify, distribute and sell this software and
its documentation for any purpose and without fee is hereby granted, provided that the above copyright notices
appear in all copies and that both those copyright notices and this permission notice appear in supporting
documentation, and that the names of Adobe Systems and Digital Equipment Corporation not be used in advertising or
publicity pertaining to distribution of the software without specific, written prior permission." (c) 1984-1989
Adobe Systems Incorporated, (c) 1988, 1989 Digital Equipment Corporation.
"""
import gzip
import io
import json
import os
import sys

from PIL import Image, PcfFontFile

FIRST = 32
# the second font, sans serif: X11's Lucida Sans 10 (luRS10), from Bigelow & Holmes. Its licence (xfonts-75dpi) lets
# software use it royalty-free, and asks for these notices in the code and the user's documentation; the Lucida name
# only for the fonts unmodified, so the app calls it "sans serif" (made a GEOS font, a few glyphs are clipped to
# their cells, as Schoolbook's are)
LUCIDA = ("(c) Copyright 1989 Sun Microsystems, Inc. Sun design patents pending in the U.S. and foreign\n"
          "   countries. OPEN LOOK is a trademark of AT&T. Used by written permission of the owners.\n"
          "   (c) Copyright Bigelow & Holmes 1986, 1985. Lucida is a registered trademark of Bigelow & Holmes.\n"
          "   Permission to use the Lucida trademark is hereby granted only in association with the images and\n"
          "   fonts described in this file")
NOTICES = {"ncen": "X11's Adobe New Century Schoolbook; its notice: tools/mkbookfont.py", "luRS": LUCIDA}
BOOK_FIRST = 128
# what English (and the odd French or German word in) a pulp story needs: quotes and dashes first
BOOK_CHARS = "‘’“”—–…" + "éèêëàâäáíïîóôöúüñçæœ" + "É£°"     # 30 of the 31 places
assert BOOK_FIRST + len(BOOK_CHARS) - 1 <= 158


def load(path):
    """{unicode: (glyph image (mode 1), left bearing, advance, ascent, descent)}"""
    data = open(path, "rb").read()
    if path.endswith(".gz"):
        data = gzip.decompress(data)
    f = PcfFontFile.PcfFontFile(io.BytesIO(data), "iso8859-1")
    fp, _fmt, i16, _i32 = f._getformat(PcfFontFile.PCF_BDF_ENCODINGS)
    fc, lc, fr, lr = (i16(fp.read(2)) for _ in range(4))
    i16(fp.read(2))                                     # the default character
    cols = lc - fc + 1
    offs = [i16(fp.read(2)) for _ in range(cols * (lr - fr + 1))]
    metrics = f._load_metrics()
    bitmaps = f._load_bitmaps(metrics)
    glyphs = {}
    for r in range(fr, lr + 1):
        for c in range(fc, lc + 1):
            o = offs[(r - fr) * cols + (c - fc)]
            if o != 0xFFFF:
                _xs, _ys, left, _right, width, ascent, descent, _a = metrics[o]
                glyphs[r * 256 + c] = (bitmaps[o], left, width, ascent, descent)
    return glyphs


def build(path):
    """(GEOS font bytes, {code: advance}, baseline, height, clipped characters)"""
    glyphs = load(path)
    codes = [(c, chr(c)) for c in range(FIRST, 127)] + [(BOOK_FIRST + i, ch) for i, ch in enumerate(BOOK_CHARS)]
    missing = [ch for _c, ch in codes if ord(ch) not in glyphs]
    if missing:
        raise SystemExit(f"not in the font: {''.join(missing)}")
    ascent = max(glyphs[c][3] for c in range(FIRST, 127))
    descent = max(glyphs[c][4] for c in range(FIRST, 127))
    h = ascent + descent
    last = codes[-1][0]
    widths = {}
    for code in range(FIRST, last + 1):
        widths[code] = 0
    for code, ch in codes:
        widths[code] = glyphs[ord(ch)][2]
    total = sum(widths.values())
    img = Image.new("1", (total, h), 0)
    clipped = []
    x = 0
    for code in range(FIRST, last + 1):
        w = widths[code]
        if w:
            bm, left, _adv, a, d = glyphs[ord(dict(codes)[code])]
            if a > ascent or d > descent or left < 0 or left + bm.width > w:
                clipped.append(dict(codes)[code])
            cell = Image.new("1", (w, h), 0)
            cell.paste(bm, (left, ascent - a))
            img.paste(cell, (x, 0))
        x += w
    row = (total + 7) // 8
    n = last - FIRST + 1
    index = 8
    bits = index + 2 * (n + 1)
    out = [ascent - 1, row & 0xff, row >> 8, h, index & 0xff, index >> 8, bits & 0xff, bits >> 8]
    x = 0
    for code in range(FIRST, last + 2):
        out += [x & 0xff, x >> 8]
        x += widths.get(code, 0)
    px = img.load()
    for y in range(h):
        for b in range(row):
            v = 0
            for k in range(8):
                xx = b * 8 + k
                if xx < total and px[xx, y]:
                    v |= 0x80 >> k
            out.append(v)
    return out, widths, ascent - 1, h, clipped


def main(path, name, header, table):
    out, widths, baseline, h, clipped = build(path)
    if clipped:
        print(f"clipped to their cells: {''.join(clipped)}", file=sys.stderr)
    with open(header, "w") as f:
        f.write(f"/* {os.path.basename(path)} ({NOTICES.get(os.path.basename(path)[:4], 'its notice: tools/mkbookfont.py')}) as a\n"
                f"   GEOS font: tools/mkbookfont.py, which also writes the server's widths ({os.path.basename(table)}); height {h},\n"
                f"   baseline {baseline}; codes 32-126 and {BOOK_FIRST}-{BOOK_FIRST + len(BOOK_CHARS) - 1} */\n")
        f.write(f"#define {name.upper()}_H {h}\n")
        f.write(f"#define {name.upper()}_SIZE {len(out)}\n")
        f.write(f"const unsigned char {name}[{len(out)}] = {{\n")
        for i in range(0, len(out), 16):
            f.write("    " + ", ".join(f"0x{v:02x}" for v in out[i:i + 16]) + ",\n")
        f.write("};\n")
    with open(table, "w") as f:
        json.dump({"font": os.path.basename(path), "height": h, "baseline": baseline,
                   "chars": {ch: BOOK_FIRST + i for i, ch in enumerate(BOOK_CHARS)},
                   "widths": [widths.get(c, 0) for c in range(FIRST, BOOK_FIRST + len(BOOK_CHARS))]},
                  f, ensure_ascii=False, indent=0)
        f.write("\n")
    print(f"{name}: {len(out)} bytes, height {h}, baseline {baseline}", file=sys.stderr)


if __name__ == "__main__":
    main(*sys.argv[1:5])
