#!/usr/bin/python3
"""d64cvt: a C64 disk image's (.d64) GEOS files as convert files (.cvt), for GEOS on the Atari.

    tools/d64cvt.py list DISK.D64...
    tools/d64cvt.py extract DISK.D64 OUTDIR [NAME...]

C64 GEOS software mostly comes as .d64 disk images. "list" shows each disk's GEOS files: name, GEOS type
(application, desk accessory, font, document...), sequential or VLIR, size in blocks, GEOS class and author, and
its plain C64 files. "extract" writes the GEOS files (all, or the ones named) as .cvt files, the way Convert 2.5
does: for geos-tnfsd's folder (drive B), the GEOS Store's packages, or CVT Install on the Atari.

Not every C64 GEOS program runs on the Atari port: fonts and documents do; programs that write to the C64's
hardware (sprites, SID sound, the RS-232 port, a printer port) don't. geos-atari's README-Atari.md, "Compatibility".

A .d64: 35 (or 40) tracks of 256-byte blocks, 21, 19, 18 or 17 to a track; the directory from track 18 sector 1,
8 entries of 32 bytes a block. A GEOS entry has its header block's track and sector at 21-22, its structure
(0 sequential, 1 VLIR) at 23, its GEOS type at 24. A convert file: the entry's 30 bytes and "PRG formatted GEOS
file V1.0" (VLIR) or "SEQ ..." in a 254-byte block, the header block (254 bytes, without its link), a VLIR file's
record table (a record's blocks and its last block's link byte, (0,$ff) a record without data), then the data, a
VLIR record's in whole 254-byte blocks but the last record's last block, cut after its bytes.
"""

import argparse
import os
import sys

TYPES = {0: "non-GEOS", 1: "BASIC", 2: "assembly", 3: "data", 4: "system", 5: "desk acc", 6: "application",
         7: "document", 8: "font", 9: "printer", 10: "input", 11: "disk drv", 12: "boot", 13: "temp",
         14: "auto-exec", 15: "input128"}


def spt(t):
    return 21 if t <= 17 else 19 if t <= 24 else 18 if t <= 30 else 17


class D64:
    def __init__(self, path):
        self.d = open(path, "rb").read()
        self.tracks = 40 if len(self.d) >= 196608 else 35

    def block(self, t, s):
        if not 1 <= t <= self.tracks or s >= spt(t):
            raise ValueError(f"bad block {t},{s}")
        off = sum(spt(x) for x in range(1, t)) * 256 + s * 256
        return self.d[off:off + 256]

    def chain(self, t, s):
        out, seen = [], set()
        while t:
            if (t, s) in seen or len(seen) > 800:
                raise ValueError("chain loops")
            seen.add((t, s))
            b = self.block(t, s)
            out.append(b)
            t, s = b[0], b[1]
        return out

    def entries(self):
        t, s, seen = 18, 1, set()
        while t and (t, s) not in seen:
            seen.add((t, s))
            b = self.block(t, s)
            for i in range(8):
                e = b[i * 32 + 2:i * 32 + 32]
                if e[0] & 7:
                    yield bytes(e)
            t, s = b[0], b[1]

    def disk_name(self):
        return self.block(18, 0)[0x90:0xa0].rstrip(b"\xa0").decode("latin-1")


def name(e):
    return e[3:19].rstrip(b"\xa0").decode("latin-1")


def is_geos(e):
    return e[19] != 0 and e[22] != 0


def info(dk, e):
    h = dk.block(e[19], e[20])
    cls = h[0x4d:0x4d + 20].split(b"\0")[0].decode("latin-1")
    author = h[0x61:0x61 + 20].split(b"\0")[0].decode("latin-1")
    return cls, author


def to_cvt(dk, e):
    vlir = e[21] == 1
    ent = bytearray(e) + bytes(254 - 30)
    ent[30:58] = (b"PRG" if vlir else b"SEQ") + b" formatted GEOS file V1.0"
    hdr = dk.block(e[19], e[20])[2:]
    out = bytearray(ent) + hdr
    if not vlir:
        for b in dk.chain(e[1], e[2]):
            out += b[2:] if b[0] else b[2:b[1] + 1]
        return bytes(out)
    idx = dk.block(e[1], e[2])
    recs, data = bytearray(254), bytearray()
    last = None
    for r in range(127):
        t, s = idx[2 + 2 * r], idx[3 + 2 * r]
        if t == 0:
            recs[2 * r], recs[2 * r + 1] = 0, s
            continue
        blocks = dk.chain(t, s)
        recs[2 * r], recs[2 * r + 1] = len(blocks), blocks[-1][1]
        for b in blocks:
            data += b[2:] if b[0] else b[2:b[1] + 1].ljust(254, b"\0")
        last = (len(data), 254 - (blocks[-1][1] - 1))
    if last:
        data = data[:last[0] - last[1]]       # the last record's last block cut after its bytes
    return bytes(out + recs + data)


def safe_name(n):
    return "".join(c if c.isalnum() or c in " -_." else "_" for c in n) or "unnamed"


def do_list(paths, geos_only):
    for p in paths:
        dk = D64(p)
        print(f"== {os.path.basename(p)}  [{dk.disk_name()}]")
        for e in dk.entries():
            n = name(e)
            if not is_geos(e):
                if not geos_only:
                    print(f"   {n:16}  (plain C64 file, {e[28] | e[29] << 8} blocks)")
                continue
            try:
                cls, author = info(dk, e)
            except ValueError as x:
                cls, author = f"? {x}", ""
            print(f"   {n:16}  {TYPES.get(e[22], e[22]):11} {'VLIR' if e[21] else 'SEQ ':4} "
                  f"{e[28] | e[29] << 8:4} blk  {cls:20} {author}")


def do_extract(path, outdir, want, force):
    dk = D64(path)
    os.makedirs(outdir, exist_ok=True)
    found = set()
    for e in dk.entries():
        if not is_geos(e) or (want and name(e) not in want):
            continue
        found.add(name(e))
        out = os.path.join(outdir, safe_name(name(e)) + ".cvt")
        if os.path.exists(out) and not force:
            print(f"{out}: there already (--force to write over it)")
            continue
        try:
            data = to_cvt(dk, e)
        except ValueError as x:
            print(f"{name(e)}: not extracted, {x}")
            continue
        open(out, "wb").write(data)
        print(f"{out}: {TYPES.get(e[22], e[22])}, {len(data)} bytes")
    for n in sorted(want - found):
        print(f"{n}: no GEOS file of that name on the disk (names are as \"list\" shows them)")


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n", 2)[2],
                                 formatter_class=argparse.RawDescriptionHelpFormatter,
                                 epilog="examples:\n"
                                        "  tools/d64cvt.py list ~/c64/geos/*.d64\n"
                                        "  tools/d64cvt.py extract \"GeoPrint.D64\" ~/mygeos FONTVIEWER\n"
                                        "  tools/d64cvt.py extract Applications.D64 out/ Cory Commodore")
    sub = ap.add_subparsers(dest="cmd", required=True, metavar="{list,extract}")
    lp = sub.add_parser("list", help="the disks' files")
    lp.add_argument("d64", nargs="+", help=".d64 disk images")
    lp.add_argument("--geos", action="store_true", help="only the GEOS files, not the plain C64 ones")
    xp = sub.add_parser("extract", help="GEOS files as .cvt files")
    xp.add_argument("d64", help="a .d64 disk image")
    xp.add_argument("outdir", help="the folder for the .cvt files (made if it isn't there)")
    xp.add_argument("names", nargs="*", help="the GEOS files to extract, as \"list\" shows them (default: all)")
    xp.add_argument("-f", "--force", action="store_true", help="write over .cvt files that are there")
    a = ap.parse_args(argv)
    try:
        if a.cmd == "list":
            do_list(a.d64, a.geos)
        else:
            do_extract(a.d64, a.outdir, set(a.names), a.force)
    except (OSError, ValueError) as x:
        sys.exit(f"d64cvt: {x}")


if __name__ == "__main__":
    main()
