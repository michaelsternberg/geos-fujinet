#!/usr/bin/python3
"""Tests for md2geowrite: python3 tools/test_md2geowrite.py"""

import os
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import md2geowrite as m  # noqa: E402
import mkfontwidths  # noqa: E402  (it puts geos-atari's tools on the path: geosimg reads the documents back)
import geosimg  # noqa: E402

FONTS = m.Fonts()


def pages(md):
    data, n = m.convert(md, "Test", fonts=FONTS)
    entry, header, kind, (records, _) = geosimg.parse_cvt(data)
    return entry, header, kind, [r[2] for r in records[:n]], records


def unpack(b, n):
    """GEOS's compacted bitmap, n bytes of it: (the bytes, how many of b it took); no BIGCOUNT (md2geowrite's)"""
    out, i = bytearray(), 0
    while len(out) < n:
        c = b[i]
        if c < 128:
            out += bytes([b[i + 1]]) * c
            i += 2
        else:
            out += b[i + 1:i + 1 + c - 128]
            i += 1 + c - 128
    return bytes(out), i


def image(folder, name, w, h):
    """a grey ramp, black at the left"""
    from PIL import Image
    im = Image.new("L", (w, h))
    im.putdata([x * 255 // (w - 1) for _ in range(h) for x in range(w)])
    im.save(os.path.join(folder, name))


def pic_at(t):
    """where the page's first picture escape is ($10 is a ruler's alignment byte too: its record and what follows
    tell them apart)"""
    return next(i for i in range(len(t) - 5) if t[i] == m.ESC_GRAPHICS and 64 <= t[i + 4] < 127
                and t[i + 5] in (m.CR, m.ESC_GRAPHICS))


def picture_doc(md, folder, narrow=False):
    """(the first page's text, the records) of md with its images in folder"""
    data, _ = m.convert(md, "Test", fonts=FONTS, base=folder, narrow=narrow)
    _, _, _, (records, _) = geosimg.parse_cvt(data)
    return records[0][2], records


class TestMd2GeoWrite(unittest.TestCase):
    def test_font_widths_are_the_fonts(self):
        # md2geowrite's own table (it needs neither the fonts nor geos-atari): as the fonts on the disk have them
        self.assertEqual(m.FONT_WIDTHS, mkfontwidths.font_widths(),
                         "the fonts changed: tools/mkfontwidths.py's table into md2geowrite.py")

    def test_a_geowrite_document(self):
        entry, header, kind, text, records = pages("# Title\n\nSome *text*.\n")
        self.assertEqual(kind, "VLIR")
        self.assertEqual(entry[22], m.APP_DATA)
        self.assertEqual(bytes(header[0x4b:0x5b]), m.CLASS)
        self.assertEqual(len(text), 1)
        self.assertEqual(text[0][0], m.ESC_RULER)
        self.assertEqual(text[0][-1], 0)                        # the last page ends with $00
        self.assertTrue(all(c == 0 and last == 0xFF for c, last, _ in records[1:]))

    def test_styles(self):
        t = pages("Plain **bold** *italic*\n")[3][0]
        self.assertIn(m.cardset(m.BODY, m.BOLD) + b"bold", t)
        self.assertIn(m.cardset(m.BODY, m.ITALIC) + b"italic", t)
        self.assertIn(m.cardset(m.HEADING[1], m.BOLD), pages("# H\n")[3][0])

    def test_a_table_on_tab_stops(self):
        t = pages("Before\n| Drive | Size |\n|---|---|\n| A | 8 MB |\n| B | `x` |\n\nAfter\n")[3][0]
        w = FONTS.width("Drive", m.BODY, m.BOLD)
        self.assertIn(m.ruler(0, 0, tabs=[w + m.CELL_GAP]), t)
        self.assertIn(m.cardset(m.BODY, m.BOLD | m.UNDERLINE) + b"Drive", t)
        self.assertIn(b"A\t8 MB\r", t)
        self.assertIn(b"\t" + m.cardset(m.CODE, 0) + b"x\r", t)       # (`code` in a cell: monospaced)
        self.assertIn(b"Before\r", t)                 # (the paragraph ends where the table starts)

    def test_a_wide_table_is_monospaced(self):
        row = "| " + " | ".join(["quite a few words in this cell, enough"] * 4) + " |\n"
        paras = m.parse("| a | b | c | d |\n|---|---|---|--:|\n" + row, FONTS)
        lines = [p.runs[0][0] for p in paras]
        self.assertTrue(all(p.font == m.CODE for p in paras))
        self.assertTrue(lines[0].startswith("+-") and lines[-1] == lines[0])
        self.assertTrue(all(len(x) <= m.MONO_COLS for x in lines))
        self.assertGreater(len(lines), 5)               # (cells wrapped)

    def test_ten_columns_are_monospaced(self):
        paras = m.parse("|" + "a|" * 10 + "\n|" + "-|" * 10 + "\n", FONTS)
        self.assertEqual(paras[0].font, m.CODE)

    def test_code_is_monospaced(self):
        t = pages("Type `RUN` now\n\n```\nx = 1\n```\n")[3][0]
        self.assertIn(m.cardset(m.CODE, 0) + b"RUN" + m.cardset(m.BODY, 0) + b" now", t)
        self.assertIn(m.cardset(m.CODE, 0) + b"x = 1", t)
        self.assertEqual(m.CODE, (m.COMMODORE, 10))

    def test_task_list_hangs_on_a_tab(self):
        t = pages("- [ ] check this\n- [x] done\n")[3][0]
        self.assertIn(b"[  ]\tcheck this\r", t)
        self.assertIn(b"[x]\tdone\r", t)
        self.assertIn(m.ruler(28, 0, tabs=[28]), t)

    def test_pages_break_between_paragraphs(self):
        md = "\n\n".join(f"Paragraph {i} " + "word " * 60 for i in range(40))
        text = pages(md)[3]
        self.assertGreater(len(text), 1)
        for t in text[:-1]:
            self.assertEqual(t[-2:], b"\r\x0c")                 # a whole paragraph, then $0C
        for t in text:
            self.assertEqual(t[0], m.ESC_RULER)                 # each page starts with its ruler
        ps = m.paginate(FONTS, m.parse(md))
        for pg in ps:
            self.assertLessEqual(sum(m.height(FONTS, p) + (m.line(m.BODY) if g else 0) for p, g in pg), m.PAGE)

    def test_a_heading_stays_with_its_text(self):
        md = "\n\n".join(["text " * 80] * 7 + ["## Heading", "text " * 80])
        for pg in m.paginate(FONTS, m.parse(md)):
            self.assertFalse(pg[-1][0].keep)

    def test_compacted_bitmaps_unpack(self):
        for data in (bytes(300), bytes(range(256)) * 2, b"\x01\x02\x02\x03\x03\x03" * 40, b"\xff" * 127 + b"\x00"):
            self.assertEqual(unpack(m.compact(data), len(data))[0], data)

    def test_a_picture(self):
        with tempfile.TemporaryDirectory() as d:
            image(d, "wide.png", 900, 60)
            t, recs = picture_doc("Before\n\n![a ramp](wide.png)\n\nAfter\n", d)
        esc = pic_at(t)
        cards, h, rec = t[esc + 1], t[esc + 2] | t[esc + 3] << 8, t[esc + 4]
        self.assertEqual((cards, rec), (m.RIGHT // 8 + 1, 64))     # wider than the column: the whole line
        self.assertEqual(t[esc + 5], m.CR)
        r = recs[64][2]
        self.assertEqual((r[0], r[1] | r[2] << 8), (cards, h))
        self.assertEqual(h % 8, 0)
        bits, used = unpack(r[3:], cards * h)
        self.assertEqual(unpack(r[3 + used:], cards * h // 8)[0], b"\xbf" * (cards * h // 8))   # its colours
        self.assertEqual(bits[0], 0xff)                            # the ramp's black end
        self.assertIn(b"After\r", t)

    def test_a_tall_picture_is_in_strips(self):
        with tempfile.TemporaryDirectory() as d:
            image(d, "tall.png", 400, 900)
            t, recs = picture_doc("![tall](tall.png)\n", d)
        strips = []
        i = pic_at(t)
        while t[i] == m.ESC_GRAPHICS:                              # one after another, no paragraph end between
            strips.append((t[i + 1], t[i + 2] | t[i + 3] << 8, t[i + 4]))
            i += 5
        self.assertEqual(t[i], m.CR)
        self.assertGreater(len(strips), 1)
        self.assertEqual([s[2] for s in strips], list(range(64, 64 + len(strips))))
        for cards, h, rec in strips:
            self.assertLessEqual(h, m.STRIP)
            self.assertLessEqual(len(recs[rec][2]), m.STRIP_BYTES)
        self.assertLessEqual(sum(s[1] for s in strips), m.PIC_MAX_H + 7)     # no taller than a page

    def test_an_img_width_and_narrow(self):
        with tempfile.TemporaryDirectory() as d:
            image(d, "shot.png", 640, 400)
            t, _ = picture_doc('<img src="shot.png" alt="x" width=415>\n', d)
            self.assertEqual(t[pic_at(t) + 1], 30)  # half the column: half the line
            t, _ = picture_doc("![x](shot.png)\n", d, narrow=True)
        cards = t[pic_at(t) + 1]
        self.assertEqual(cards, m.NARROW // 8)
        self.assertIn(m.ruler(0, 0, cards * 8 - 1, align=m.CENTER), t)     # at the left margin

    def test_pictures_not_here_are_their_alt_text(self):
        with tempfile.TemporaryDirectory() as d:
            t, recs = picture_doc("![a badge](https://example.com/b.svg)\n\n![gone](no.png)\n", d)
        self.assertRaises(StopIteration, pic_at, t)
        self.assertIn(b"[a badge]\r", t)
        self.assertIn(b"[gone]\r", t)
        self.assertEqual(recs[64][2], b"")

    def test_ascii(self):
        self.assertEqual(m.ascii_text("café ‘q’ → Straße"), "cafe 'q' -> Strasse")
        self.assertEqual(m.runs("[a link](http://x) and `code` \\*"),
                         [("a link and ", 0), ("code", m.INLINE_CODE), (" *", 0)])
        self.assertEqual(m.runs("`code` x", m.BOLD, 0), [("code x", m.BOLD)])


if __name__ == "__main__":
    unittest.main()
