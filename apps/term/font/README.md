# vt.fnt, vtibm.fnt

`vt.fnt` is the VT100 font of **Ice-T**, the Atari 8-bit terminal program by Itay Chamiel. It is used here under the GNU General Public License v3, the same licence as geos-fujinet.

- Source: <https://github.com/itaych/Ice-T>, `fonts/vt.fnt` and `fonts/vtibm.fnt`.
- Commit: b78f7e9e188ed0ea1202dec9d38218e2714808fa (13 July 2025).

`tools/mkvtfont.py` turns it into the FujiNet Terminal's glyph table at build time. It also takes Ice-T's graphics-set table and its two-letter control glyphs from `src/vtv.asm`.

`vtibm.fnt` is Ice-T's IBM PC font: characters 128-255 of code page 437, for ANSI BBSes. `tools/mkvtfont.py hi` packs it for record 5, which loads it into the font's upper half for an ANSI session.

`west.txt` holds the Western European letters (Latin-1's, Œ œ Ÿ €) that `vtibm.fnt` hasn't got, drawn for this project in Ice-T's style; `tools/mkvtfont.py hi` puts them, and `vtibm.fnt`'s, in the Intl set.
