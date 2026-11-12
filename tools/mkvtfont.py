#!/usr/bin/python3
"""The FujiNet Terminal's 4x8 font from Ice-T's VT100 font: mkvtfont.py vt.fnt vtfont.s

Ice-T (Itay Chamiel, GPL-3.0, https://github.com/itaych/Ice-T) draws 80 columns with 4x8 characters. Its
fonts/vt.fnt is 128 characters x 8 bytes in the Atari's internal order (ASCII 32-95, then 0-31, then 96-127), each
glyph 3 dots wide plus a gap and stored in both nibbles. The ASCII 0-31 places hold the VT100 line drawing glyphs.

The output is a ca65 file for apps/term/screen.s:
  _vt_font   8 planes of 166 bytes: plane y holds line y of every glyph, by glyph number. Glyphs 0-127 are ASCII
             (0-31: line drawing), 128-133 Ice-T's two-letter glyphs (HT FF CR LF NL VT), 134-135 blank, 136-165
             blank: the user's language's letters, put there at start-up (apps/term/lang.c, tools/mkvtlang.py).
  _vt_gfx    32 bytes: the glyph for ASCII 95-126 in the DEC special graphics set (ESC ( 0), Ice-T's graftabl.
Each byte keeps both nibbles, so screen.s masks the half of the screen byte a column uses.
"""

import sys

# Ice-T src/vtv.asm: the glyph (as an ASCII code; 128+ the two-letter glyphs) for ASCII 95-126 as graphics
GRAFTABL = [32, 6, 0, 128, 129, 130, 131, 7, 8,
            132, 133, 3, 5, 17, 26, 19, 15, 16,
            20, 21, 25, 1, 4, 24, 23, 124,
            9, 10, 11, 12, 13, 14]
# Ice-T src/vtv.asm "digraph": the control-character symbols of the graphics set, not in the font file
DIGRAPH = [
    [170, 238, 170, 0, 119, 34, 34, 0],     # HT
    [238, 204, 136, 0, 119, 102, 68, 0],    # FF
    [238, 136, 238, 0, 119, 102, 85, 0],    # CR
    [136, 136, 238, 0, 119, 102, 68, 0],    # LF
    [204, 170, 170, 0, 68, 68, 119, 0],     # NL
    [170, 170, 68, 0, 119, 34, 34, 0],      # VT
]
GLYPHS = 166


def internal(a):
    """the Atari internal code of ASCII a: where its glyph is in the font file"""
    if a < 32:
        return a + 64
    if a < 96:
        return a - 32
    return a


def convert(fnt):
    if len(fnt) != 1024:
        raise SystemExit(f"a font file is 1024 bytes, not {len(fnt)}")
    glyphs = [fnt[internal(a) * 8:internal(a) * 8 + 8] for a in range(128)] + DIGRAPH
    glyphs += [bytes(8)] * (GLYPHS - len(glyphs))
    gfx = [128 + (v & 0x7f) if v >= 128 else v for v in GRAFTABL]
    return glyphs, gfx


def rows(data, per=16):
    for i in range(0, len(data), per):
        yield "        .byte " + ",".join(f"${b:02x}" for b in data[i:i + per])


def main():
    if len(sys.argv) != 3:
        raise SystemExit(__doc__.split("\n")[0])
    glyphs, gfx = convert(open(sys.argv[1], "rb").read())
    out = ["; made by tools/mkvtfont.py from Ice-T's vt.fnt (Itay Chamiel, GPL-3.0): do not edit",
           "        .export _vt_font, _vt_gfx", "        .rodata", "_vt_font:"]
    for y in range(8):
        out.append(f"; line {y}")
        out += rows([g[y] for g in glyphs])
    out += ["_vt_gfx:"] + list(rows(gfx))
    open(sys.argv[2], "w").write("\n".join(out) + "\n")


if __name__ == "__main__":
    main()
