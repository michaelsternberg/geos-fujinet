#!/usr/bin/python3
"""Tests for md2geowrite: python3 tools/test_md2geowrite.py"""

import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import md2geowrite as m  # noqa: E402
import geosimg  # noqa: E402  (md2geowrite put geos-atari's tools on the path)

FONTS = m.Fonts()


def pages(md):
    data, n = m.convert(md, "Test", fonts=FONTS)
    entry, header, kind, (records, _) = geosimg.parse_cvt(data)
    return entry, header, kind, [r[2] for r in records[:n]], records


class TestMd2GeoWrite(unittest.TestCase):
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

    def test_ascii(self):
        self.assertEqual(m.ascii_text("café ‘q’ → Straße"), "cafe 'q' -> Strasse")
        self.assertEqual(m.runs("[a link](http://x) and `code` \\*"),
                         [("a link and ", 0), ("code", m.INLINE_CODE), (" *", 0)])
        self.assertEqual(m.runs("`code` x", m.BOLD, 0), [("code x", m.BOLD)])


if __name__ == "__main__":
    unittest.main()
