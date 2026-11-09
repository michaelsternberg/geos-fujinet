# vt.fnt

`vt.fnt` is the VT100 font of **Ice-T**, the Atari 8-bit terminal program by Itay Chamiel. It is used here under the GNU General Public License v3, the same licence as geos-fujinet.

- Source: <https://github.com/itaych/Ice-T>, `fonts/vt.fnt`.
- Commit: b78f7e9e188ed0ea1202dec9d38218e2714808fa (13 July 2025).

`tools/mkvtfont.py` turns it into the FujiNet Terminal's glyph table at build time. It also takes Ice-T's graphics-set table and its two-letter control glyphs from `src/vtv.asm`.
