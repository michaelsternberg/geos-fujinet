#!/usr/bin/python3
"""The FujiNet Terminal's 4x8 font from Ice-T's fonts

    mkvtfont.py vt.fnt vtfont.s        the font (screen.s's, in record 0)
    mkvtfont.py hi vtibm.fnt vthi.h    the upper half's two sets, for record 5 (apps/term/lang.c)

Ice-T (Itay Chamiel, GPL-3.0, https://github.com/itaych/Ice-T) draws 80 columns with 4x8 characters. Its
fonts/vt.fnt is 128 characters x 8 bytes in the Atari's internal order (ASCII 32-95, then 0-31, then 96-127), each
glyph 3 dots wide plus a gap and stored in both nibbles. The ASCII 0-31 places hold the VT100 line drawing glyphs.

The font is ca65 for apps/term/screen.s:
  _vt_font   glyphs 0-127: 8 planes of 129 bytes, plane y holds line y of every glyph, by glyph number. ASCII (0-31:
             line drawing). Each byte keeps both nibbles, so screen.s masks the half of the screen byte a column
             uses. Byte 128 of each plane: room for an upper glyph unpacked there by screen.s to be drawn.
  _vt_hi     glyphs 128-255, two to a byte (512 bytes, zeroed: record 5 fills them): 8 bytes a pair, a line
             each; glyph 128+i in the high nibble of pair i's bytes, 192+i in the low.
  _vt_gfx    32 bytes: the glyph for ASCII 95-126 in the DEC special graphics set (ESC ( 0), Ice-T's graftabl.

The upper half is one of two sets, record 5's (vthi.h), copied in when a connection's character set needs it:
  vt_intl    UTF-8 hosts: 128-133 Ice-T's two-letter glyphs (HT FF CR LF NL VT), the rest blank but the user's
             language's letters from 136 on (lang.c puts them in: tools/mkvtlang.py); the first 6 pairs here
  vt_ibm     IBM PC (code page 437) for ANSI BBSes, Ice-T's fonts/vtibm.fnt (characters 128-255 in order)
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
    glyphs = [fnt[internal(a) * 8:internal(a) * 8 + 8] for a in range(128)]
    gfx = [128 + (v & 0x7f) if v >= 128 else v for v in GRAFTABL]
    return glyphs, gfx


def rows(data, per=16):
    for i in range(0, len(data), per):
        yield "        .byte " + ",".join(f"${b:02x}" for b in data[i:i + per])


def pack(glyphs):
    """128 glyphs (8 bytes each, both nibbles) two to a byte: 64 pairs of 8 lines, 128+i high, 192+i low"""
    glyphs = list(glyphs) + [bytes(8)] * (128 - len(glyphs))
    return bytes(glyphs[i][y] & 0xf0 | glyphs[64 + i][y] & 0x0f for i in range(64) for y in range(8))


def c_array(name, data):
    out = [f"static const unsigned char {name}[{len(data)}] = {{"]
    out += ["    " + ", ".join(f"0x{b:02x}" for b in data[i:i + 16]) + "," for i in range(0, len(data), 16)]
    return out + ["};"]


def main():
    if len(sys.argv) == 4 and sys.argv[1] == "hi":
        ibm = open(sys.argv[2], "rb").read()
        if len(ibm) != 1024:
            raise SystemExit(f"a font file is 1024 bytes, not {len(ibm)}")
        out = ["/* made by tools/mkvtfont.py: the font's upper half (glyphs 128-255), two to a byte as screen.s's"
               " _vt_hi; Ice-T's (Itay Chamiel, GPL-3.0) */",
               "#define VT_INTL_SIZE 48"]
        out += c_array("vt_intl", pack(DIGRAPH)[:48])
        out += c_array("vt_ibm", pack([ibm[g * 8:g * 8 + 8] for g in range(128)]))
        open(sys.argv[3], "w").write("\n".join(out) + "\n")
        return
    if len(sys.argv) != 3:
        raise SystemExit(__doc__.split("\n\n")[1])
    glyphs, gfx = convert(open(sys.argv[1], "rb").read())
    out = ["; made by tools/mkvtfont.py from Ice-T's vt.fnt (Itay Chamiel, GPL-3.0): do not edit",
           "        .export _vt_font, _vt_hi, _vt_gfx", "        .data", "_vt_font:"]
    for y in range(8):
        out.append(f"; line {y}")
        out += rows([g[y] for g in glyphs] + [0])
    out += ["_vt_gfx:"] + list(rows(gfx))
    out += ["        .bss", "_vt_hi: .res 512"]
    open(sys.argv[2], "w").write("\n".join(out) + "\n")


if __name__ == "__main__":
    main()
