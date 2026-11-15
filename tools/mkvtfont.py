#!/usr/bin/python3
"""The FujiNet Terminal's 4x8 font from Ice-T's fonts

    mkvtfont.py vt.fnt vtfont.s        the font (screen.s's, in record 0)
    mkvtfont.py hi vtibm.fnt west.txt vthi.h
                                       the upper half's two sets, for record 5 (apps/term/lang.c), and the VT100
                                       code's Latin-1 table (apps/term/emu.c)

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

The upper half is one of two sets, record 5's (vthi.h, VT_HI_FONT), copied in when a connection's character set
needs it:
  vt_intl    UTF-8 hosts: 128-133 Ice-T's two-letter glyphs (HT FF CR LF NL VT); 136-165 blank, for the user's
             language's letters (lang.c puts them in: tools/mkvtlang.py); the rest Western Europe's letters (all
             of Latin-1's but Icelandic's) and Œ œ Ÿ € ¡ ¿ « »: Ice-T's IBM PC glyphs where code page 437 has them,
             font/west.txt's (drawn in their style) where it hasn't
  vt_ibm     IBM PC (code page 437) for ANSI BBSes, Ice-T's fonts/vtibm.fnt (characters 128-255 in order)
And for emu.c (VT_HI_LATIN1): latin1, U+00A0-00FF's glyphs in the Intl set (a stand-in where it hasn't one: an
ASCII letter, or VT100's line drawing glyph), and GL_OE, GL_oe, GL_Ydiaer, GL_EURO.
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


# the Intl set's letters and signs besides the language's: Latin-1's letters but × ÷ and Icelandic's Ð Þ ð þ, then
WEST = [chr(c) for c in range(0xc0, 0x100) if chr(c) not in "×÷ÐÞðþ"] + list("¡¿«»ŒœŸ€")
FREE = [134, 135] + list(range(166, 256))           # (128-133 the two-letter glyphs, 136-165 the language's)
# U+00A0-00FF without a glyph in the set: an ASCII stand-in, or (0x80 | c) VT100's line drawing glyph for c
STANDIN = (" !c\x80*Y|S\"ca<--r-" "\x81\x82" "23'uP\x83,1o>????" "AAAAAAACEEEEIIII" "DNOOOOOxOUUUUYPs"
           "aaaaaaaceeeeiiii" "dnooooo/ouuuuypy")
STANDIN_GFX = {0x80: "}", 0x81: "f", 0x82: "g", 0x83: "~"}     # £ ° ± ·


def read_glyphs(path):
    """font/west.txt: '= U+XXXX X' and 8 rows of 4 dots, as lang.txt's: {letter: 8 bytes, both nibbles}"""
    out, lines = {}, open(path, encoding="utf-8").read().split("\n")
    for i, ln in enumerate(lines):
        if ln.startswith("= "):
            rows = lines[i + 1:i + 9]
            if len(rows) != 8 or any(len(r) != 4 or set(r) - set("#.") for r in rows):
                raise SystemExit(f"{path}: {ln}: 8 rows of 4 (# or .) wanted")
            out[ln.split()[2]] = bytes(int(r.replace("#", "1").replace(".", "0"), 2) * 17 for r in rows)
    return out


def intl(ibm, west):
    """the Intl set's 128 glyphs, and each letter's glyph number"""
    glyphs, at = list(DIGRAPH) + [bytes(8)] * 122, {}
    for ch, slot in zip(WEST, FREE):
        try:
            b = ch.encode("cp437")[0]
            g = ibm[(b - 128) * 8:(b - 128) * 8 + 8]
        except UnicodeEncodeError:
            if ch not in west:
                raise SystemExit(f"west.txt: no glyph for {ch}")
            g = west[ch]
        glyphs[slot - 128] = bytes(g)
        at[ch] = slot
    return glyphs, at


def latin1(at):
    """U+00A0-00FF: each one's glyph number"""
    out = []
    for c in range(0xa0, 0x100):
        s = STANDIN[c - 0xa0]
        if chr(c) in at:
            out.append(at[chr(c)])
        elif ord(s) >= 0x80:
            out.append(GRAFTABL[ord(STANDIN_GFX[ord(s)]) - 95])
        else:
            out.append(ord(s))
    return bytes(out)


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
    if len(sys.argv) == 5 and sys.argv[1] == "hi":
        ibm = open(sys.argv[2], "rb").read()
        if len(ibm) != 1024:
            raise SystemExit(f"a font file is 1024 bytes, not {len(ibm)}")
        glyphs, at = intl(ibm, read_glyphs(sys.argv[3]))
        out = ["/* made by tools/mkvtfont.py: the font's upper half (glyphs 128-255), two to a byte as screen.s's"
               " _vt_hi, Ice-T's (Itay Chamiel, GPL-3.0) and font/west.txt's; the Latin-1 letters' glyphs */",
               "#ifdef VT_HI_FONT"]
        out += c_array("vt_intl", pack(glyphs))
        out += c_array("vt_ibm", pack([ibm[g * 8:g * 8 + 8] for g in range(128)]))
        out += ["#endif", "#ifdef VT_HI_LATIN1"]
        out += c_array("latin1", latin1(at))
        out += [f"#define GL_OE {at['Œ']}", f"#define GL_oe {at['œ']}", f"#define GL_Ydiaer {at['Ÿ']}",
                f"#define GL_EURO {at['€']}", "#endif"]
        open(sys.argv[4], "w").write("\n".join(out) + "\n")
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
