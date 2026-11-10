#!/usr/bin/python3
"""The Atari's screen as ANTIC shows it, from a memory dump: emushot's PNGs (run_app.py) are screen memory in
order, but after the terminal scrolls its rows aren't in order there (each line has its own address in the
terminal's display list, apps/term/screen.s).

    render.py MEM.bin LBL OUT.png       (run_app.py --mem's dump, the program's labels: apps/build/atari/term.lbl)
"""
import os
import sys

sys.path.insert(0, os.path.join(os.environ.get("GEOS_ATARI", os.path.join(os.path.dirname(os.path.abspath(
    __file__)), "..", "..", "..", "..", "..", "geos-atari")), "tools"))
import emushot  # noqa: E402


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    mem = open(sys.argv[1], "rb").read()
    lbl = {ln.split()[2].lstrip("."): int(ln.split()[1], 16) for ln in open(sys.argv[2]) if len(ln.split()) == 3}
    pc = mem[lbl["_scr_dlstart"]] | mem[lbl["_scr_dlstart"] + 1] << 8
    lines = []
    while len(lines) < 200:
        op = mem[pc]
        if op == 0x70:                  # 8 blank lines
            pc += 1
        elif op == 0x4f:                # a hi-res line with its address
            a = mem[pc + 1] | mem[pc + 2] << 8
            lines.append(mem[a:a + 40])
            pc += 3
        else:
            sys.exit(f"display list: {op:02x} at {pc:04x}")
    emushot.png(sys.argv[3], b"".join(lines))


if __name__ == "__main__":
    main()
