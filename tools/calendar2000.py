#!/usr/bin/python3
"""Calendar (the desk accessory, "Calendar I  V1.2") for the 21st century: a patched copy of its .cvt.

    tools/calendar2000.py CALENDAR.CVT OUT.CVT

GEOS keeps the year in 2 digits (0-99; its kernal goes from 99 to 0, 1999 to 2000). Calendar puts "19" in front
of it: two digits at $0406-$0407, used where it starts (from GEOS's date) and where a year is typed in. They are
made "20", so 26 is 2026 (and 88, GEOS's own date without a clock, 2088).
"""

import sys

CLASS = b"Calendar I  V1.2"
LOAD = 0x0400
CENTURY = 0x0406        # its "19"
DATA = 2 * 254          # a sequential file's data in a .cvt: after the directory entry and the header block


def main():
    src, out = sys.argv[1:3]
    d = bytearray(open(src, "rb").read())
    header = d[254:2 * 254]
    if header[0x4b:0x4b + len(CLASS)] != CLASS or header[0x45] | header[0x46] << 8 != LOAD:
        raise SystemExit(f"{src}: not {CLASS.decode()} at ${LOAD:04X}")
    at = DATA + CENTURY - LOAD
    if d[at:at + 2] != b"\x01\x09":
        raise SystemExit(f"{src}: no 1, 9 at ${CENTURY:04X}")
    d[at:at + 2] = b"\x02\x00"
    open(out, "wb").write(d)


if __name__ == "__main__":
    main()
