#!/usr/bin/python3
"""GEOS bitmaps from ASCII art ('#' black, anything else white).

    mkicon.py raw ART.txt OUT.raw          a 24x21 file icon (63 bytes) for grc65's `icon "OUT.raw"`
    mkicon.py c ART.txt OUT.h NAME...      C arrays of compacted bitmaps for BitmapUp, one per art block
    mkicon.py array ART.txt OUT.h NAME     a 24x21 file icon as a C array (63 bytes), for a file a program saves

An art file holds blocks: a line `= name` then the rows (all as wide, a multiple of 8 pixels).
"""

import sys


def read_art(path):
    blocks = {}
    name = None
    for line in open(path):
        line = line.rstrip("\n")
        if line.startswith("= "):
            name = line[2:].strip()
            blocks[name] = []
        elif name is not None and line.strip() != "":
            blocks[name].append(line)
    for name, rows in blocks.items():
        w = max(len(r) for r in rows)
        w = (w + 7) // 8 * 8
        blocks[name] = [r.ljust(w) for r in rows]
    return blocks


def to_bytes(rows):
    out = bytearray()
    for r in rows:
        for x in range(0, len(r), 8):
            b = 0
            for k in range(8):
                if r[x + k] == "#":
                    b |= 0x80 >> k
            out.append(b)
    return out


def compact(data):
    """GEOS BitmapUp compaction: 128+n then n bytes as they are (n<=91), or n then a byte repeated n times."""
    out = bytearray()
    i = 0
    while i < len(data):
        run = 1
        while i + run < len(data) and data[i + run] == data[i] and run < 127:
            run += 1
        if run >= 3:
            out += bytes([run, data[i]])
            i += run
            continue
        j = i
        lit = bytearray()
        while j < len(data) and len(lit) < 91:
            r = 1
            while j + r < len(data) and data[j + r] == data[j] and r < 3:
                r += 1
            if r >= 3:
                break
            lit.append(data[j])
            j += 1
        out += bytes([128 + len(lit)]) + lit
        i = j
    return out


def main():
    mode, art = sys.argv[1], sys.argv[2]
    blocks = read_art(art)
    if mode == "raw":
        rows = next(iter(blocks.values()))
        if len(rows) != 21 or len(rows[0]) != 24:
            raise SystemExit(f"{art}: a file icon is 24x21, this is {len(rows[0])}x{len(rows)}")
        open(sys.argv[3], "wb").write(to_bytes(rows))
    elif mode == "c":
        out = ["/* made by tools/mkicon.py from " + art.split("/")[-1] + " */"]
        for name in sys.argv[4:] or blocks:
            rows = blocks[name]
            data = compact(to_bytes(rows))
            out.append(f"#define {name.upper()}_W {len(rows[0]) // 8}")
            out.append(f"#define {name.upper()}_H {len(rows)}")
            out.append(f"static const unsigned char {name}[] = {{")
            for k in range(0, len(data), 16):
                out.append("    " + ", ".join(f"0x{b:02x}" for b in data[k:k + 16]) + ",")
            out.append("};")
        open(sys.argv[3], "w").write("\n".join(out) + "\n")
    elif mode == "array":
        name = sys.argv[4]
        rows = next(iter(blocks.values()))
        if len(rows) != 21 or len(rows[0]) != 24:
            raise SystemExit(f"{art}: a file icon is 24x21, this is {len(rows[0])}x{len(rows)}")
        data = to_bytes(rows)
        out = ["/* made by tools/mkicon.py from " + art.split("/")[-1] + ": a file icon for the header block */",
               f"static const unsigned char {name}[63] = {{"]
        for k in range(0, 63, 15):
            out.append("    " + ", ".join(f"0x{b:02x}" for b in data[k:k + 15]) + ",")
        out.append("};")
        open(sys.argv[3], "w").write("\n".join(out) + "\n")
    else:
        raise SystemExit(__doc__)


if __name__ == "__main__":
    main()
