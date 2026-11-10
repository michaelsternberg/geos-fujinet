#!/usr/bin/python3
"""Screen copies as text: inverse cells in swapped case, glyphs that aren't ASCII (line drawing) as #.

    screens.py FILE.scr...              build/emu's (playback.py's nNN.scr)
    screens.py --mem MEM.bin LBL        the Atari's, from a memory dump (run_app.py --mem) and the program's labels
"""
import sys

ROWS, COLS = 24, 80


def cell(c, a):
    s = chr(c) if 32 <= c < 127 else "#"
    return s.swapcase() if a & 1 else s


def from_scr(path):
    d = open(path, "rb").read()
    rows = [(d[r * 160:r * 160 + 80], d[r * 160 + 80:r * 160 + 160]) for r in range(ROWS)]
    return rows, (d[-3], d[-2])


def labels(path):
    return {ln.split()[2].lstrip("."): int(ln.split()[1], 16) for ln in open(path) if len(ln.split()) == 3}


def from_mem(path, lbl):
    """The screen copy (term.h: SH_CHR $6000, SH_ATR $6780, rows through srow) and the cursor."""
    m = open(path, "rb").read()
    srow = m[lbl["_srow"]:lbl["_srow"] + ROWS]
    rows = [(m[0x6000 + s * 80:0x6000 + s * 80 + 80], m[0x6780 + s * 80:0x6780 + s * 80 + 80]) for s in srow]
    return rows, (m[lbl["_cur_r"]], m[lbl["_cur_c"]])


def show(rows, cursor, title):
    print("==", title, "cursor", cursor)
    for r, (c, a) in enumerate(rows):
        print("%2d|%s|" % (r, "".join(cell(x, y) for x, y in zip(c, a))))


def main():
    if len(sys.argv) == 4 and sys.argv[1] == "--mem":
        show(*from_mem(sys.argv[2], labels(sys.argv[3])), sys.argv[2])
    elif len(sys.argv) > 1:
        for f in sys.argv[1:]:
            show(*from_scr(f), f)
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main()
