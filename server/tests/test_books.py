"""FujiNet Books (geosnet/books.py): an EPUB read, its pages laid out in the app's font, the library's answers.
No network: a small EPUB made here, shaped as Project Gutenberg's ebookmaker makes them."""

import io
import os
import sqlite3
import sys
import tempfile
import unittest
import zipfile

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from geosnet import books  # noqa: E402

OPF = """<?xml version="1.0"?><package xmlns="http://www.idpf.org/2007/opf"><manifest>
<item href="cover.jpg" id="c" media-type="image/jpeg" properties="cover-image"/>
<item href="pic.jpg" id="p" media-type="image/jpeg"/>
<item href="wrap0000.xhtml" id="w" media-type="application/xhtml+xml" properties="svg"/>
<item href="toc.xhtml" id="nav" media-type="application/xhtml+xml" properties="nav"/>
<item href="text.xhtml" id="t" media-type="application/xhtml+xml"/>
</manifest><spine><itemref idref="w"/><itemref idref="t"/></spine></package>"""

NAV = """<html><body><nav><ol>
<li><a href="text.xhtml#title">THE STORY</a></li><li><a href="text.xhtml#toc">CONTENTS</a></li>
<li><a href="text.xhtml#ch1">CHAPTER 1</a></li><li><a href="text.xhtml#cap">A caption</a></li>
<li><a href="text.xhtml#ch2">CHAPTER 2</a></li></ol></nav></body></html>"""

TEXT = """<html><head><title>x</title><style>p {}</style></head><body>
<header class="pg-boilerplate pgheader" id="pg-header"><h2>The Project Gutenberg eBook of The Story</h2>
<p>This eBook is for the use of anyone anywhere.</p>
<div>*** START OF THE PROJECT GUTENBERG EBOOK THE STORY ***</div></header>
<p>[Transcriber's note: This etext was produced from Astounding Science Fiction March 1959.]</p>
<h1 id="title">THE STORY</h1>
<h2 id="toc">CONTENTS</h2>
<h5><a href="text.xhtml#ch1" class="pginternal">CHAPTER 1</a></h5>
<h2 id="ch1">CHAPTER 1</h2>
<p>It was a <i>dark and stormy</i> night;
the rain fell in torrents—except at occasional intervals.</p>
<div class="figcenter"><img alt="" src="pic.jpg"/></div>
<h3 id="cap"><i>A caption</i></h3>
<p class="ph3">2</p>
<p>&#8220;Who goes there?&#8221; he said.<br/>A second line.</p>
<blockquote><p>A quoted letter.</p></blockquote>
<h2 id="ch2">CHAPTER 2</h2>
<p>""" + " ".join(["word"] * 600) + """</p>
<section class="pg-boilerplate" id="pg-footer"><h2>THE FULL PROJECT GUTENBERG LICENSE</h2><p>Legal.</p></section>
</body></html>"""

RDF = """<rdf:RDF><pgterms:ebook><dcterms:title>The story</dcterms:title>
<dcterms:creator><pgterms:agent><pgterms:name>Writer, Anne (Anne Q.)</pgterms:name></pgterms:agent></dcterms:creator>
<pgterms:marc520>"The Story" is a tale. (This is an automatically generated summary.)</pgterms:marc520>
</pgterms:ebook></rdf:RDF>""".encode()


def make_epub(cover_name="cover.jpg"):
    b = io.BytesIO()
    with zipfile.ZipFile(b, "w") as z:
        z.writestr("mimetype", "application/epub+zip")
        z.writestr("META-INF/container.xml", '<container><rootfiles><rootfile full-path="OEBPS/content.opf"/>'
                                             "</rootfiles></container>")
        z.writestr("OEBPS/content.opf", OPF.replace("cover.jpg", cover_name))
        z.writestr("OEBPS/toc.xhtml", NAV)
        z.writestr("OEBPS/text.xhtml", TEXT)
        z.writestr("OEBPS/wrap0000.xhtml", "<html><body><img src='cover.jpg'/></body></html>")
        z.writestr("OEBPS/" + cover_name, b"JPEGDATA")
        z.writestr("OEBPS/pic.jpg", b"PICDATA")
    return b.getvalue()


class TestEpub(unittest.TestCase):
    def setUp(self):
        self.work = books.read_epub(make_epub())

    def test_blocks(self):
        kinds = [(k, t) for k, t, _x in self.work.blocks]
        plain = [t.replace(books.ITALICON, "").replace(books.PLAINTEXT, "") for _k, t in kinds]
        self.assertNotIn("The Project Gutenberg eBook of The Story", plain)     # the boilerplate
        self.assertFalse(any("License" in t or "LICENSE" in t for t in plain))
        self.assertFalse(any(t.startswith("[Transcriber") for t in plain))
        self.assertNotIn("CONTENTS", plain)                                     # and the list after it
        self.assertEqual([t for k, t in kinds if k == "H"], ["THE STORY", "CHAPTER 1", "CHAPTER 2"])
        self.assertIn(("C", "2"), kinds)                                        # a numbered section
        self.assertIn(("Q", "A quoted letter."), kinds)
        pic = [b for b in self.work.blocks if b[0] == "P"]
        self.assertEqual(pic, [("P", "A caption", "OEBPS/pic.jpg")])            # its caption, the heading after it
        self.assertEqual(self.work.cover, "OEBPS/cover.jpg")
        para = next(t for k, t in kinds if t.startswith("It was"))
        self.assertIn(books.ITALICON + "dark and stormy" + books.PLAINTEXT, para)
        self.assertNotIn("\n", para)                    # the file's line end is a space
        self.assertIn("he said.\nA second line.", next(t for k, t in kinds if "Who goes" in t))   # <br>

    def test_source(self):
        note = books.epub_note(make_epub().replace(b"*** START", b"*** START")) or ""
        self.assertEqual(books.guess_source("This etext was produced from Weird Tales April 1929. Extensive"),
                         (1929, "Weird Tales, Apr 1929"))
        self.assertEqual(books.guess_source("produced from Astounding Science Fiction March 1959"),
                         (1959, "Astounding Science Fiction, Mar 1959"))
        # a serial's issues, a season, a quoted name; a book's note: no magazine
        self.assertEqual(books.guess_source("produced from Amazing Stories August, September and October 1928. Ex"),
                         (1928, "Amazing Stories, Aug-Oct 1928"))
        self.assertEqual(books.guess_source("produced from Galaxy Magazine October and December 1962."),
                         (1962, "Galaxy Magazine, Oct & Dec 1962"))
        self.assertEqual(books.guess_source("produced from Weird Tales May, July 1941 Extensive"),
                         (1941, "Weird Tales, May & Jul 1941"))
        self.assertEqual(books.guess_source("produced from Planet Stories Fall 1944."), (1944, "Planet Stories, Fall 1944"))
        self.assertEqual(books.guess_source('produced from "Astounding Science Fiction," February, 1957.'),
                         (1957, "Astounding Science Fiction, Feb 1957"))
        self.assertEqual(books.guess_source("produced from the 1949 book A Martian Odyssey and Others by"), (None, None))
        self.assertEqual(books.guess_source("COPYRIGHT, 1953, BY ROCKHILL RADIO"), (1953, None))
        self.assertEqual(books.guess_source("produced from Weird Tales August-September 1936. Extensive"),
                         (1936, "Weird Tales, Aug-Sep 1936"))
        self.assertEqual(books.guess_source("produced from Worlds of If January 1962. Extensive"),
                         (1962, "Worlds of If, Jan 1962"))
        self.assertEqual(books.guess_source("CAPTIVES OF THE FLAME Copyright \u00a9, 1963, by Ace Books"), (1963, None))
        self.assertEqual(books.guess_source("nothing here"), (None, None))
        self.assertIsInstance(note, str)

    def test_rdf(self):
        m = books.read_rdf(RDF)
        self.assertEqual(m["author"], "Anne Writer")
        self.assertEqual(m["summary"], '"The Story" is a tale.')
        self.assertEqual(books.title_case("The Dunwich horror"), "The Dunwich Horror")
        self.assertEqual(books.title_case("War of the worlds"), "War of the Worlds")
        self.assertEqual(books.title_case("The blonde from Barsoom"), "The Blonde from Barsoom")


class TestLayout(unittest.TestCase):
    def test_font_codes(self):
        t = books.book_text("“Celæno”—yes…")
        self.assertTrue(all(32 <= ord(c) < 127 or 128 <= ord(c) <= 157 for c in t))
        self.assertEqual(len(t), 13)                                            # a code each
        self.assertEqual(books.book_text("Œuvre"), "OEuvre")                     # not in the font: spelled

    def test_widths(self):
        self.assertEqual(books.width("ab"), books.char_width("a") + books.char_width("b"))
        self.assertEqual(books.width(books.BOLDON + "ab"), books.width("ab") + 2)  # GEOS's bold: a pixel more
        self.assertEqual(books.width(books.ITALICON + "ab" + books.PLAINTEXT), books.width("ab"))

    def test_wrap_fits(self):
        text = books.book_text("It was a " + books.ITALICON + "dark and stormy night; the rain fell in torrents"
                               + books.PLAINTEXT + " except at occasional intervals, when it was checked. " * 4)
        lines = books.wrap(text, 200, 12)
        self.assertEqual(lines[0][0], 12)
        for x, s, _off in lines:
            self.assertLessEqual(x + books.width(s), 200)
        # the italics carried over: a line that starts inside them starts with the code
        self.assertTrue(lines[1][1].startswith(books.ITALICON))
        # the offsets point into the text
        self.assertTrue(text[lines[1][2]:].startswith(lines[1][1].lstrip(books.STYLES).split(" ")[0]))
        long = books.wrap("x" * 200, 100)
        self.assertTrue(all(books.width(s) <= 100 for _x, s, _o in long))

    def test_pages(self):
        work = books.read_epub(make_epub())
        pages = books.layout(work, 300, 13)
        self.assertGreater(len(pages), 3)
        for pos, chapter, rows in pages:
            self.assertLessEqual(len(rows), 13)
            self.assertNotEqual(rows[0], books.EMPTY)
            for kind, x, s, _e in rows:
                if kind == "L":
                    self.assertLessEqual(x + books.width(s), 300, s)
        poss = [p for p, _c, _r in pages]
        self.assertEqual(poss, sorted(poss))
        # a chapter starts a page; the title's page has only headings, so CHAPTER 1 follows on its own
        self.assertTrue(any(r[2] == books.BOLDON + "CHAPTER 2" for r in pages[[c for _p, c, _r in pages]
                                                                               .index("CHAPTER 2")][2][:1]))
        # the picture's button: two rows, the second empty
        for _p, _c, rows in pages:
            for i, r in enumerate(rows):
                if r[0] == "I":
                    self.assertEqual(r[3], ("OEBPS/pic.jpg", "A caption"))
                    self.assertEqual(rows[i + 1] if i + 1 < len(rows) else books.EMPTY, books.EMPTY)


class TestLibrary(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        d = self.tmp.name
        with open(os.path.join(d, "books.toml"), "w") as f:
            f.write('[[book]]\nid = 1\nsynopsis = "' + "A tale told at length. " * 20 + '"\n'
                    '[[book]]\nid = 2\nyear = 1913\n[[book]]\nid = 3\n'
                    '[[book]]\nid = 4\ntitle = "The Zebra"\nauthor = "Ann Aardvark"\nsort = "Aardvark, Ann"\n'
                    'cover = "covers/4.jpg"\n'
                    '[[book]]\nid = 5\ntitle = "A Beginning"\nyear = 1960\n')
        db = sqlite3.connect(os.path.join(d, "books.db"))
        db.execute("CREATE TABLE books (id INTEGER PRIMARY KEY, epub BLOB, rdf BLOB, fetched TEXT)")
        db.execute("INSERT INTO books VALUES (1, ?, ?, '')", (make_epub(), RDF))
        db.execute("INSERT INTO books VALUES (2, ?, ?, '')", (make_epub("9-cover.png"), RDF))
        for bid in (4, 5):
            db.execute("INSERT INTO books VALUES (?, ?, ?, '')", (bid, make_epub(), RDF))
        db.commit()
        db.close()
        self.library = books.Library(os.path.join(d, "books.toml"), os.path.join(d, "books.db"))

    def tearDown(self):
        self.tmp.cleanup()

    def test_list(self):
        lines = books.list_response(self.library, 0, 20).splitlines()
        # by the author's last name, then the year (1's from the EPUB: 1959; 2's from books.toml: 1913; 5's
        # 1960), then the title without its article; 3 isn't fetched: left out
        self.assertEqual(lines, ["LIST|4|0", "J|0|1|1|1|1|1|1|1|1|1|1|1|1|1|1|1|1|1|1|1|1|1|1|4|4|4", "W|4|The Zebra|Ann Aardvark", "W|2|The Story|Anne Writer",
                                 "W|1|The Story|Anne Writer", "W|5|A Beginning|Anne Writer"])
        # a window: rows to move on, back to its start and on from its end
        self.assertEqual(books.list_response(self.library, 2, 1).splitlines(),
                         ["LIST|4|2", "J|0|1|1|1|1|1|1|1|1|1|1|1|1|1|1|1|1|1|1|1|1|1|1|4|4|4", "W|0|Earlier works...|1", "W|1|The Story|Anne Writer",
                          "W|0|More works...|3"])
        # as many as fit in the room the app has (the J line counted: 55 of it)
        self.assertEqual(books.list_response(self.library, 0, 20, room=155).splitlines()[-2:],
                         ["W|2|The Story|Anne Writer", "W|0|More works...|2"])

    def test_letters(self):
        # where each letter's first is (or the next letter's), in the whole list: by the author's last name, or by
        # the title without its article; none: the list's length
        self.assertEqual(books.letters(["anderson", "asimov", "bixby", "howard"]).split("|")[1:9],
                         ["0", "2", "3", "3", "3", "3", "3", "3"])
        self.assertEqual(books.letters(["2 b r 0 2 b", "lost world"]).split("|")[-1], "2")
        by_title = books.list_response(self.library, 0, 20, by_title=True).splitlines()[1].split("|")
        self.assertEqual((by_title[1], by_title[2], by_title[19], by_title[20], by_title[26]), ("0", "0", "1", "3", "3"))

    def test_app_ids(self):
        # the app's numbers are 16 bits: a work past 65535 is sent as its low 16, and found again from them
        lib = books.Library(os.path.join(self.tmp.name, "none.toml"), "")
        lib.entries = [{"id": 68283}, {"id": 21}]
        self.assertEqual((books.app_id(68283), lib.real(2747), lib.real(21), lib.real(5)), (2747, 68283, 21, 5))

    def test_list_views(self):
        # by title, without its article
        self.assertEqual([r.split("|")[2] for r in books.list_response(self.library, 0, 20, by_title=True)
                          .splitlines()[2:]], ["A Beginning", "The Story", "The Story", "The Zebra"])
        self.assertEqual(books.authors_response(self.library).splitlines(),
                         ["LIST|2|0", "J|0" + "|1" * 22 + "|2|2|2", "W|0|All authors|4", "W|1|Ann Aardvark|1", "W|2|Anne Writer|3"])
        self.assertEqual(books.list_response(self.library, 0, 20, author=2).splitlines()[0], "LIST|3|0")
        self.assertEqual(books.list_response(self.library, 0, 20, author=9).splitlines(), ["LIST|0|0"])
        self.assertEqual(books.list_response(self.library, 0, 20, ids={4, 5, 3}).splitlines(),
                         ["LIST|2|0", "W|4|The Zebra|Ann Aardvark", "W|5|A Beginning|Anne Writer"])

    def test_info(self):
        named = []
        lines = books.info_response(self.library, 1, 300, 3, lambda u: named.append(u) or "ab12").splitlines()
        self.assertEqual(lines[0], "BOOK|1|The Story|Anne Writer|1959|3|Astounding Science Fiction, Mar 1959|ab12")
        self.assertEqual(len(lines), 4)
        self.assertTrue(all(s.startswith("S|") for s in lines[1:]))
        self.assertTrue(lines[3].endswith(books.FONTS["book"].ellipsis))              # cut, with an ellipsis
        self.assertEqual(named, ["book:1:cover"])
        # PG's made-up cover (<n>-cover.png): none; the year from books.toml
        self.assertEqual(books.info_response(self.library, 2, 300, 3, lambda u: "x").splitlines()[0],
                         "BOOK|2|The Story|Anne Writer|1913|3|Astounding Science Fiction, Mar 1959|")
        self.assertIn("ERR", books.info_response(self.library, 3, 300, 3))

    def test_page(self):
        body = books.page_response(self.library, 1, 300, 13, page=2)
        head = body.splitlines()[0].split("|")
        self.assertEqual(head[:2], ["PAGE", "2"])
        pages = int(head[2])
        last = books.page_response(self.library, 1, 300, 13, page=999).splitlines()[0].split("|")
        self.assertEqual(int(last[1]), pages)
        # a position: the page it's on
        pos = int(books.page_response(self.library, 1, 300, 13, page=3).splitlines()[0].split("|")[3])
        self.assertEqual(books.page_response(self.library, 1, 300, 13, pos=pos + 1).splitlines()[0].split("|")[1], "3")
        self.assertIn("ERR", books.page_response(self.library, 3, 300, 13))
        pic = [r for p in range(1, pages + 1)
               for r in books.page_response(self.library, 1, 300, 13, page=p, name_picture=lambda u: "pp").splitlines()
               if r.startswith("I|")]
        self.assertEqual(len(pic), 1)
        self.assertTrue(pic[0].startswith("I|pp|") and pic[0].endswith("|A caption|A caption"))

    def test_contents(self):
        lines = books.contents_response(self.library, 1, 300, 13).splitlines()
        head = lines[0].split("|")
        self.assertEqual(head[:2], ["TOC", "3"])
        self.assertEqual([r.split("|")[2] for r in lines[1:]], ["THE STORY", "CHAPTER 1", "CHAPTER 2"])
        # each on the page with its heading (a chapter starts a page, unless that page has only headings so far)
        pages = self.library.pages(1, 300, 13)
        for r in lines[1:]:
            n, title = int(r.split("|")[1]), r.split("|")[2]
            self.assertIn(books.BOLDON + title, [row[2] for row in pages[n - 1][2]])
        self.assertIn("ERR", books.contents_response(self.library, 3, 300, 13))

    def test_marks(self):
        """bookmarks kept as characters: each's page, chapter and first words, in the order asked"""
        pages = self.library.pages(1, 300, 13)
        last = pages[-1][0]
        lines = books.marks_response(self.library, 1, 300, 13, [last + 1, 0]).splitlines()
        self.assertEqual(lines[0], "MARKS|2|%d" % len(pages))
        m = lines[1].split("|")
        self.assertEqual((m[0], m[1], m[2]), ("M", str(last + 1), str(len(pages))))
        self.assertTrue(m[4])
        self.assertNotIn(books.BOLDON, lines[2])
        self.assertEqual(lines[2].split("|")[2], "1")
        self.assertIn("ERR", books.marks_response(self.library, 3, 300, 13, [0]))

    def test_fonts(self):
        """each font lays the book out with its own widths: the system font with the language's letters"""
        try:
            pages = {}
            for name, lang in (("book", ""), ("sans", ""), ("system", "de"), ("system", "")):
                books.use_font(name, lang)
                laid = self.library.pages(1, 300, 13)
                pages[name, lang] = laid
                for _p, _c, rows in laid:
                    for kind, x, t, _e in rows:
                        self.assertLessEqual(x + books.width(t), 300)
            self.assertNotEqual(pages["book", ""], pages["system", "de"])
            books.use_font("system", "de")
            self.assertEqual(books.book_text("Grüße — “so”"), "Gr\x82\x83e - \"so\"")
            self.assertEqual(books.font().ellipsis, "...")
            books.use_font("system", "xx")                     # (a language without letters: ASCII)
            self.assertEqual(books.book_text("ü"), "u")
            books.use_font("nonesuch")
            self.assertIs(books.font(), books.FONTS["book"])
        finally:
            books.use_font()

    def test_sections(self):
        """a story without chapters: its numbered sections"""
        w = books.Work([("H", "A Story", None), ("C", "1", None), ("T", "Words. " * 400, None),
                        ("C", "II.", None), ("T", "More words. " * 400, None)], None, 2000, "")
        marks = []
        pages = books.layout(w, 300, 13, marks)
        self.assertEqual([(k, t) for _p, k, t in marks], [("H", "A Story"), ("S", "1"), ("S", "II")])
        self.assertGreater(len(pages), 4)

    def test_prepared(self):
        """a cover of our own (books.toml's cover =) is shown as it is; the EPUB's pictures are evened out"""
        self.assertTrue(self.library.prepared(4, "cover"))
        self.assertFalse(self.library.prepared(4, "OEBPS/pic.jpg"))
        self.assertFalse(self.library.prepared(1, "cover"))

    def test_image(self):
        self.assertEqual(self.library.image(1, "cover"), b"JPEGDATA")
        self.assertEqual(self.library.image(1, "OEBPS/pic.jpg"), b"PICDATA")
        with self.assertRaises(ValueError):
            self.library.image(2, "cover")


if __name__ == "__main__":
    unittest.main()
