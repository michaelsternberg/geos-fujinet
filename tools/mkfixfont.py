#!/usr/bin/env python3
"""A GEOS font (characters 32 to 127) from a fixed-width X11 PCF font, as a C array.

    mkfixfont.py /usr/share/fonts/X11/misc/6x9.pcf.gz codefont > apps/reader/codefont.h

The X11 misc-fixed fonts are in the public domain. A GEOS font: a header (the baseline: rows above it; the
bitstream's bytes a row; the height; the index's and the bitstream's offsets from the font's start), the index (97
words: each character's first pixel column in the bitstream, 32 to 128), then the bitstream, a row at a time.
"""
import gzip
import io
import os
import sys
import tempfile

from PIL import Image, ImageDraw, ImageFont, PcfFontFile

FIRST, LAST = 32, 127


def main(path, name):
    data = open(path, "rb").read()
    if path.endswith(".gz"):
        data = gzip.decompress(data)
    with tempfile.TemporaryDirectory() as tmp:
        PcfFontFile.PcfFontFile(io.BytesIO(data)).save(os.path.join(tmp, "f"))
        font = ImageFont.load(os.path.join(tmp, "f.pil"))
    w = font.getbbox("MM")[2] - font.getbbox("M")[2]   # the advance
    cells = "".join(chr(c) for c in range(FIRST, LAST + 1))
    h = font.font.getsize(cells)[1]                     # the cell's height
    n = LAST - FIRST + 1
    img = Image.new("1", (w * n, h), 0)
    d = ImageDraw.Draw(img)
    for i, c in enumerate(cells):
        if c != chr(127):
            d.text((i * w, 0), c, font=font, fill=1)
    row = (w * n + 7) // 8
    px = img.load()
    m = (ord("M") - FIRST) * w                      # the baseline: M's last row (GEOS's system font's: 6)
    baseline = max(y for y in range(h) for x in range(m, m + w) if px[x, y])
    index = 8
    bits = index + 2 * (n + 1)
    out = [baseline, row & 0xff, row >> 8, h, index & 0xff, index >> 8, bits & 0xff, bits >> 8]
    for i in range(n + 1):
        out += [(i * w) & 0xff, (i * w) >> 8]
    for y in range(h):
        for b in range(row):
            v = 0
            for k in range(8):
                x = b * 8 + k
                if x < w * n and px[x, y]:
                    v |= 0x80 >> k
            out.append(v)
    print(f"/* {os.path.basename(path)} (X11 misc-fixed, public domain) as a GEOS font: tools/mkfixfont.py;"
          f" {w}x{h}, baseline {baseline} */")
    print(f"#define {name.upper()}_W {w}")
    print(f"static const unsigned char {name}[{len(out)}] = {{")
    for i in range(0, len(out), 16):
        print("    " + ", ".join(f"0x{v:02x}" for v in out[i:i + 16]) + ",")
    print("};")


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
