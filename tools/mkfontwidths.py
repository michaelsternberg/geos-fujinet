#!/usr/bin/env python3
"""md2geowrite's font widths (FONT_WIDTHS), from the GEOS fonts on the disk, as Python to paste into md2geowrite.py.

    tools/mkfontwidths.py

University, California and Roma from geos-atari's ramdisk/cvt-320k (GEOS_ATARI=dir, default next to this checkout;
its tools/geosimg.py reads them), Commodore from platforms/atari/cvt/COMMODOR.CVT. md2geowrite lays out its pages
with these widths, so it needs neither the fonts nor geos-atari. test_md2geowrite.py checks the table against them.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
GEOS_ATARI = os.path.abspath(os.environ.get("GEOS_ATARI", os.path.join(HERE, "..", "..", "geos-atari")))
sys.path.insert(0, os.path.join(GEOS_ATARI, "tools"))
import geosimg  # noqa: E402

FONT_DIR = os.path.join(GEOS_ATARI, "ramdisk", "cvt-320k")
FONT_FILES = {1: os.path.join(FONT_DIR, "UNIVERSI.CVT"), 2: os.path.join(FONT_DIR, "CALIFORN.CVT"),
              3: os.path.join(FONT_DIR, "ROMA.CVT"), 26: os.path.join(HERE, "..", "platforms", "atari", "cvt",
                                                                       "COMMODOR.CVT")}


def font_widths():
    """{(font ID, size): the widths of characters 32-127}: a font's record per size, its index's differences."""
    widths = {}
    for fid, path in FONT_FILES.items():
        _, _, _, data = geosimg.parse_cvt(open(path, "rb").read())
        for size, (count, _, b) in enumerate(data[0]):
            if count:
                io = b[4] | b[5] << 8
                idx = [b[io + 2 * j] | b[io + 2 * j + 1] << 8 for j in range(97)]
                widths[(fid, size)] = bytes(idx[j + 1] - idx[j] for j in range(96))
    return widths


def main():
    print("FONT_WIDTHS = {")
    for key, w in sorted(font_widths().items()):
        h = w.hex()
        print(f'    {key}: bytes.fromhex("{h[:96]}"')
        print(f'    {" " * len(str(key))}                 "{h[96:]}"),')
    print("}")


if __name__ == "__main__":
    main()
