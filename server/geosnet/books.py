"""FujiNet Books: a curated library of Project Gutenberg's science fiction and fantasy, its works laid out as the
app's screens of text (apps/books).

    GET /v1/books/list?from=0&n=20&w=300&lines=5
        LIST|<works>, then per work: BOOK|<id>|<title>|<author>|<year>|<minutes>|<source>|<cover's picture id>
        and S|<x>|<synopsis line> (at most lines, wrapped to w)
    GET /v1/books/page?id=<id>&p=<n>|pos=<pos>&w=300&lines=13
        PAGE|<n>|<pages>|<pos>|<chapter>, then a record a row, top to bottom:
        L|<x>|<text>        a line of text at x pixels from the text's left (indents, centred lines)
        I|<picture id>|<x>|<caption>    a picture's button, two rows (the second: an empty L); its caption cut to
                            fit, at x
        L||                 an empty row

The works are server/books.toml's, in its order (its overrides: year, source, synopsis, cover); their EPUB3s and
catalogue records are fetched once (tools/books_fetch.py) into a SQLite file (BOOKS_DB, server/books.db):
gutenberg.org is never asked while the apps read.

The text is in the app's font (bookfont.json, tools/mkbookfont.py: New Century Schoolbook): codes 32-126 and its
own 128-157 (curly quotes, dashes, the ellipsis, accented letters); GEOS's style codes (BOLDON, ITALICON,
PLAINTEXT) mark headings and emphasis. The server breaks the lines and the pages with the font's widths, so that
the app only draws them: a page's lines are the ones it shows. pos: a page's first character in the work's text,
for a place that outlives a change of layout (a bookmark): page?pos= answers the page it's on.
"""

import bisect
import html
import html.parser
import io
import json
import os
import posixpath
import re
import sqlite3
import sys
import threading
import tomllib
import unicodedata
import urllib.parse
import zipfile

from . import charset as _charset
from . import text as _text
from .text import record

BOLDON, ITALICON, PLAINTEXT = "\x18", "\x19", "\x1b"
STYLES = BOLDON + ITALICON + PLAINTEXT
WPM = 250                       # reading speed, for the minutes a work takes
INDENT = 12                     # a paragraph's first line, pixels
QUOTE = 16                      # a block quote's left margin
MAX_W, MAX_LINES = 320, 30
MAX_LIST = 120         # rows in one list answer (contents' chapters; the library's works, a window of them)
KEEP_WORKS = 20        # works kept read (their EPUBs too, for their pictures), the least recently read let go
KEEP_LAYOUTS = 40      # their layouts (a font's, a page size's), the same way
LIST_BYTES = 4400      # the library's works in one answer, at most (the app's buffer: 4.5K, LIST_MAX)

_HERE = os.path.dirname(os.path.abspath(__file__))


class Font:
    """a reading font: its widths (code 32 on), the codes of its characters past ASCII ({character: code})"""

    def __init__(self, widths, codes):
        self.widths = widths
        self.codes = codes
        self.back = {chr(code): ch for ch, code in codes.items()}
        self.ellipsis = chr(codes["…"]) if "…" in codes else "..."


def _load(name):
    with open(os.path.join(_HERE, name), encoding="utf-8") as f:
        return json.load(f)


# the app's fonts (the request's font=): "book" New Century Schoolbook (bookfont.json) and "sans" sans serif
# (sansfont.json), both tools/mkbookfont.py's, with the same codes; "system" GEOS's own font, with the letters of
# the request's language (lang=) from FujiNet Fonts (charset.py's GEOS-1: sysfont.json, tools/mkfont.py --widths),
# or ASCII alone (no lang: the disk hasn't FujiNet Fonts)
FONTS = {name: Font(j["widths"], j["chars"]) for name, j in
         (("book", _load("bookfont.json")), ("sans", _load("sansfont.json")))}
_SYSTEM = _load("sysfont.json")
_systems = {}
_font = threading.local()


def system_font(lang):
    if lang not in _systems:
        sets = _SYSTEM["sets"]
        if lang in sets:
            _systems[lang] = Font(_SYSTEM["ascii"] + sets[lang], _charset.codes(lang))
        else:
            _systems[lang] = Font(_SYSTEM["ascii"], {})
    return _systems[lang]


def use_font(name="book", lang=""):
    """the font of this thread's request: name "book", "sans" or "system" (with lang's letters); any other: the book's"""
    if name == "system":
        lang = lang if lang in _SYSTEM["sets"] else ""
        _font.key, _font.font = (name, lang), system_font(lang)
    else:
        name = name if name in FONTS else "book"
        _font.key, _font.font = (name, ""), FONTS[name]


def font():
    return getattr(_font, "font", FONTS["book"])


def font_key():
    return getattr(_font, "key", ("book", ""))


def char_width(c, bold=False):
    """a character's width in the font, as GEOS draws it: bold one more (GEOS's bold is the letter drawn twice)"""
    o = ord(c)
    if o < 32:
        return 0
    widths = font().widths
    w = widths[o - 32] if o - 32 < len(widths) else 0
    return w + 1 if bold and w else w


def width(s, bold=False):
    """a line's width; the style codes in it change it as they come"""
    w = 0
    for c in s:
        if c == BOLDON:
            bold = True
        elif c == PLAINTEXT:
            bold = False
        else:
            w += char_width(c, bold)
    return w


def book_text(s):
    """Unicode to the font's codes: its own characters, ASCII, and the rest spelled in ASCII (text.py's)"""
    out = []
    codes = font().codes
    for ch in s:
        if ch in codes:
            out.append(chr(codes[ch]))
        elif 32 <= ord(ch) < 127 or ch in STYLES or ch == "\n":
            out.append(ch)
        elif ch in "\t\r\f\v     ":
            out.append(" ")
        elif ch in ("​", "­"):            # zero-width space, soft hyphen
            continue
        else:
            out.append(_text.ascii_text(ch) or "")
    return "".join(out)


# --- the EPUB --------------------------------------------------------------------------------------------------

class Work:
    """A work read from its EPUB: blocks [(kind, text, extra)]: H a chapter's heading (a new page), h a heading
    in a chapter, T a paragraph, Q a quoted one, C a centred line, P a picture (extra: its file in the EPUB, text:
    its caption), B a break (a blank row); the cover's file; the number of words."""

    def __init__(self, blocks, cover, words, first_text):
        self.blocks, self.cover, self.words, self.first_text = blocks, cover, words, first_text


_BLOCK_TAGS = {"p", "div", "h1", "h2", "h3", "h4", "h5", "h6", "blockquote", "li", "figure", "figcaption",
               "table", "tr", "section", "header", "footer", "pre", "dd", "dt"}
_SKIP_SECTIONS = re.compile(r"^(contents|table of contents|illustrations|list of illustrations)\.?$", re.I)
_NUMBER = re.compile(r"^(\d{1,3}|[IVXLC]{1,7})\.?$")


class _Reader(html.parser.HTMLParser):
    """one XHTML file of the work to blocks"""

    def __init__(self, base, out, targets):
        super().__init__(convert_charrefs=True)
        self.base, self.out, self.targets = base, out, targets
        self.nav_heading = False        # the heading being read is one the navigation points to: a chapter
        self.heading_tag = ""
        self.buf, self.kind, self.depth_skip = [], "T", 0
        self.stack = []                 # open tags: (tag, skips, kind before)
        self.quote = 0
        self.in_caption = 0
        self.caption = []
        self.skip_section = False       # a CONTENTS or ILLUSTRATIONS list: until the next chapter heading
        self.figure = None              # a picture waiting for its caption (the heading after it, in some)

    def flush(self):
        t = "".join(self.buf)
        self.buf = []
        lines = [re.sub(r"\s+", " ", x).strip() for x in t.split("\n")]
        t = "\n".join(x for x in lines if x.replace(ITALICON, "").replace(PLAINTEXT, "").strip())
        kind, self.kind = self.kind, "T"
        nav, self.nav_heading = self.nav_heading, False
        plain = t.replace(ITALICON, "").replace(PLAINTEXT, "").replace(BOLDON, "").strip()
        if not plain:
            return
        if kind in ("H", "h"):
            if _SKIP_SECTIONS.match(plain):
                self.skip_section = True        # the contents' or the pictures' list, until the next chapter
                return
            if nav:
                self.skip_section = False
            if self.skip_section:
                return
            if self.figure is not None and not self.out[self.figure][1] and self.heading_tag not in ("h1", "h2"):
                # a picture's caption as the (h3-h6) heading after it (#21092's)
                f = self.out[self.figure]
                self.out[self.figure] = (f[0], plain, f[2])
                self.figure = None
                return
            if self.targets is not None:
                kind = "H" if nav else "h"
        if self.skip_section:
            return
        if plain.startswith("[Transcriber") or plain.startswith("[Transcriber’"):
            return
        if kind == "T" and _NUMBER.match(plain):
            kind = "C"                  # a story's numbered section (#50133's 1-10)
        if kind == "T" and self.quote:
            kind = "Q"
        self.figure = None
        self.out.append((kind, t, None))

    def handle_starttag(self, tag, attrs):
        a = dict(attrs)
        cls = a.get("class") or ""
        skip = (tag in ("script", "style", "head", "title", "table", "nav")
                or "pg-boilerplate" in cls or a.get("id") in ("pg-header", "pg-footer"))
        if tag in ("br",):
            self.buf.append("\n")
            return
        if tag in ("img", "hr", "meta", "link"):
            if self.depth_skip or self.skip_section:
                return
            if tag == "img" and a.get("src"):
                self.flush()
                src = posixpath.normpath(posixpath.join(self.base, urllib.parse.unquote(a["src"])))
                self.out.append(("P", re.sub(r"\s+", " ", a.get("alt") or "").strip(), src))
                self.figure = len(self.out) - 1
            elif tag == "hr" and self.out and self.out[-1][0] != "B":
                self.flush()
                self.out.append(("B", "", None))
            return
        self.stack.append((tag, skip))
        if skip:
            self.depth_skip += 1
            return
        if self.depth_skip:
            return
        if tag in _BLOCK_TAGS:
            self.flush()
            if tag in ("h1", "h2", "h3", "h4", "h5", "h6"):
                # a chapter: a heading the navigation points to (or, without one, h1 and h2)
                self.kind = "H" if tag in ("h1", "h2") else "h"
                self.nav_heading = self.targets is not None and a.get("id") in self.targets
                self.heading_tag = tag
            elif tag == "blockquote":
                self.quote += 1
            elif "caption" in cls or tag == "figcaption":
                self.in_caption += 1
            elif tag == "p" and re.search(r"\b(center|ph\d|centered)\b", cls):
                self.kind = "C"
        elif tag == "a" and self.kind in ("H", "h") and self.targets is not None and a.get("id") in self.targets:
            self.nav_heading = True
        elif tag in ("i", "em", "cite"):
            self.buf.append(ITALICON)
        elif tag in ("b", "strong"):
            self.buf.append(BOLDON)

    def handle_startendtag(self, tag, attrs):
        if tag in ("br", "img", "hr"):
            self.handle_starttag(tag, attrs)

    def handle_endtag(self, tag):
        if tag in ("br", "img", "hr", "meta", "link"):
            return
        # close up to the tag (an XHTML file is well formed: it's the last one open)
        while self.stack:
            t, skip = self.stack.pop()
            if skip:
                self.depth_skip -= 1
            if t == tag:
                break
        if self.depth_skip:
            return
        if tag in ("i", "em", "cite", "b", "strong"):
            self.buf.append(PLAINTEXT)
            return
        if tag in _BLOCK_TAGS:
            if self.in_caption and self.figure is not None:
                cap = re.sub(r"\s+", " ", "".join(self.buf)).strip()
                cap = cap.replace(ITALICON, "").replace(PLAINTEXT, "").replace(BOLDON, "")
                if cap:
                    f = self.out[self.figure]
                    self.out[self.figure] = (f[0], cap, f[2])
                self.buf, self.kind = [], "T"
                if "caption" in tag or tag in ("div", "figcaption"):
                    self.in_caption = max(0, self.in_caption - 1)
                return
            self.flush()
            if tag == "blockquote":
                self.quote = max(0, self.quote - 1)

    def handle_data(self, data):
        if self.depth_skip or self.skip_section and self.kind not in ("H", "h"):
            return
        self.buf.append(data.replace("\n", " "))      # the file's own line ends are spaces: only <br> breaks


def _opf(z):
    container = z.read("META-INF/container.xml").decode("utf-8", "replace")
    path = re.search(r'full-path="([^"]+)"', container).group(1)
    return path, z.read(path).decode("utf-8", "replace")


def read_epub(data):
    """an EPUB (bytes) to a Work"""
    z = zipfile.ZipFile(io.BytesIO(data))
    opf_path, opf = _opf(z)
    base = posixpath.dirname(opf_path)
    items = {}
    cover = None
    for m in re.finditer(r"<item\b([^>]*)/?>", opf):
        attrs = dict(re.findall(r'([\w:-]+)="([^"]*)"', m.group(1)))
        href = posixpath.normpath(posixpath.join(base, html.unescape(attrs.get("href", ""))))
        items[attrs.get("id")] = (href, attrs.get("media-type", ""), attrs.get("properties", ""))
        if "cover-image" in attrs.get("properties", ""):
            cover = href
    # the navigation's targets: {file: {ids}}; with fewer than two chapters in it, none (h1 and h2 are chapters)
    targets = {}
    nav = next((h for h, _m, p in items.values() if "nav" in p), None)
    if nav:
        doc = z.read(nav).decode("utf-8", "replace")
        for href in re.findall(r'<a\b[^>]*href="([^"#]*)#([^"]+)"', doc):
            f = posixpath.normpath(posixpath.join(posixpath.dirname(nav), html.unescape(href[0])))
            targets.setdefault(f, set()).add(html.unescape(href[1]))
    if sum(len(v) for v in targets.values()) < 3:
        targets = None
    blocks = []
    for idref in re.findall(r'<itemref\b[^>]*idref="([^"]+)"', opf):
        href, mtype, props = items.get(idref, ("", "", ""))
        if "xhtml" not in mtype or "svg" in props or ".wrap-" in href or posixpath.basename(href).startswith("wrap0"):
            continue                    # the cover's and the pictures' own pages (PG's ebookmaker makes them)
        r = _Reader(posixpath.dirname(href), blocks, None if targets is None else targets.get(href, set()))
        r.feed(z.read(href).decode("utf-8", "replace"))
        r.close()
        r.flush()
    # the title page's pictures before any text: the cover again, or a frontispiece kept
    blocks = [b for b in blocks if not (b[0] == "P" and b[2] == cover)]
    while blocks and blocks[0][0] == "B":
        blocks.pop(0)
    words = sum(len(b[1].split()) for b in blocks if b[0] in "TQCHh")
    first = " ".join(b[1] for b in blocks[:12] if b[0] != "P")
    return Work(blocks, cover, words, first)


def epub_note(data):
    """the transcriber's note and the front matter's text, where a work's first publication is told"""
    z = zipfile.ZipFile(io.BytesIO(data))
    out = []
    for name in z.namelist():
        if name.endswith((".xhtml", ".html", ".htm")) and len(out) < 3:
            t = re.sub(r"<[^>]+>", " ", z.read(name).decode("utf-8", "replace"))
            t = re.sub(r"\s+", " ", html.unescape(t))
            i = t.find("*** START")
            out.append(t[max(0, i):max(0, i) + 3000])     # (no marker: the text's start)
    for name in z.namelist():           # a note at the end ("End Transcriber's Note This etext was produced from")
        if name.endswith((".xhtml", ".html", ".htm")):
            t = re.sub(r"<[^>]+>", " ", z.read(name).decode("utf-8", "replace"))
            t = re.sub(r"\s+", " ", html.unescape(t))
            i = t.find("produced from")
            if i >= 0 and t[i:i + 200] not in " ".join(out):
                out.append(t[i:i + 200])
                break
    return " ".join(out)


_MONTHS = ("January February March April May June July August September October November December "
           "Jan Feb Mar Apr Jun Jul Aug Sep Sept Oct Nov Dec").split()
_SEASONS = "Spring Summer Fall Autumn Winter".split()
_WHEN = r"(?:%s)" % "|".join(_MONTHS + _SEASONS)
# "produced from <magazine> [<month or season>[, or and, another]...] <year>": a serial's issues listed
_PRODUCED = re.compile(r"produced from (?:the )?(.+?)[,.]?\s+((?:%s\.?(?:,?\s+and\s+|,\s*|\s*-\s*|\s+))*)(\d{4})"
                       % _WHEN)
_COPYRIGHT = re.compile(r"(?i)copyright,?\s*(?:©,?\s*)?(\d{4})")


def _issues(when):
    """the months or seasons a note lists, short: "Aug", "Jun-Jul", "Aug-Oct" (one after another), "Oct & Dec",
    "May & Jul", "Fall" """
    got = re.findall(_WHEN, when)
    if not got or got[0] in _SEASONS:
        return " & ".join(got)
    short = [m[:3] for m in got]
    n = ["JanFebMarAprMayJunJulAugSepOctNovDec".index(m) // 3 for m in short]
    if len(n) > 1 and all(b == a + 1 for a, b in zip(n, n[1:])):
        return f"{short[0]}-{short[-1]}"
    return " & ".join(short) if len(short) == 2 else ", ".join(short)


def guess_source(note):
    """(year, source) from a transcriber's note ("This etext was produced from Weird Tales April 1929": "Weird
    Tales, Apr 1929"; a serial's "...August, September and October 1928": "..., Aug-Oct 1928"), or a copyright
    line's year; (None, None) when neither is there. A note naming a book ("produced from the 1949 book ...")
    gives no magazine"""
    m = _PRODUCED.search(note)
    if m:
        mag = m.group(1).strip().strip("*_ \"'\u201c\u201d,")
        when = _issues(m.group(2) or "")
        book = note[m.end():m.end() + 6].lstrip().startswith("book") or mag.lower() in ("the", "a", "an")
        if len(mag) < 60 and not book:
            return int(m.group(3)), f"{mag}, {when} {m.group(3)}" if when else f"{mag}, {m.group(3)}"
    m = _COPYRIGHT.search(note)
    if m:
        return int(m.group(1)), None
    return None, None


def read_rdf(data):
    """PG's catalogue record: {title, author, summary}"""
    t = data.decode("utf-8", "replace")

    def one(pattern):
        m = re.search(pattern, t, re.S)
        return html.unescape(re.sub(r"\s+", " ", m.group(1))).strip() if m else ""
    title = one(r"<dcterms:title>(.*?)</dcterms:title>")
    creator = one(r"<dcterms:creator>.*?<pgterms:name>(.*?)</pgterms:name>")
    summary = one(r"<pgterms:marc520>(.*?)</pgterms:marc520>")
    summary = re.sub(r"\s*\(This is an automatically generated summary\.\)", "", summary)
    return {"title": title.split("\n")[0], "author": person(creator), "summary": summary,
            "sort": re.sub(r"\s*\(.*?\)", "", creator).strip()}


def person(name):
    """"Lovecraft, H. P. (Howard Phillips)" -> "H. P. Lovecraft\""""
    name = re.sub(r"\s*\(.*?\)", "", name).strip()
    if "," in name:
        last, first = name.split(",", 1)
        return f"{first.strip()} {last.strip()}"
    return name


def title_case(s):
    """PG's titles are often in sentence case ("The Dunwich horror"): a book's title as one"""
    small = {"a", "an", "and", "as", "at", "but", "by", "for", "from", "in", "into", "of", "on", "or", "the",
             "to", "with"}
    words = s.split(" ")
    return " ".join(w if (i and w.lower().rstrip(",;:.") in small) or not w[:1].islower() else w[:1].upper() + w[1:]
                    for i, w in enumerate(words))


# --- laying out -------------------------------------------------------------------------------------------------

def _styled(style, c):
    if c in (BOLDON, ITALICON):
        return style.replace(c, "") + c
    if c == PLAINTEXT:
        return ""
    return style


def wrap(t, w, first_indent=0):
    """a paragraph's text to lines [(x, text, offset)], each within w pixels, the first indented ("\n" breaks a
    line); offset: where the line starts in t. A line starts with the style codes open where it starts (the app
    draws each line from plain text)"""
    out = []
    at = 0
    for part in t.split("\n"):
        style = ""
        words, lw, x, line_style, line_at = [], 0, (first_indent if not out else 0), "", at
        for word in part.split(" "):
            if word:
                bold = BOLDON in style
                ww, sw = width(word, bold), char_width(" ", bold)
                if words and lw + sw + ww > w - x:
                    out.append((x, line_style + " ".join(words), line_at))
                    words, lw, x, line_style, line_at = [], 0, 0, style, at
                while not words and ww > w - x and len(word) > 1:
                    k = len(word)                   # a word longer than a line: cut where it fills it
                    while k > 1 and width(word[:k], bold) > w - x:
                        k -= 1
                    out.append((x, line_style + word[:k], line_at))
                    for c in word[:k]:
                        style = _styled(style, c)
                    at += k
                    word, x, line_style, line_at = word[k:], 0, style, at
                    ww = width(word, BOLDON in style)
                lw += (sw if words else 0) + ww
                words.append(word)
                for c in word:
                    style = _styled(style, c)
            at += len(word) + 1
        if words:
            out.append((x, line_style + " ".join(words), line_at))
    return out


EMPTY = ("L", 0, "", None)


def fit(t, w, cut=False):
    """a line cut to w pixels, with an ellipsis when cut (cut: it is: the ellipsis always)"""
    if not cut and width(t) <= w:
        return t
    ell = font().ellipsis
    while t and width(t + ell) > w:
        t = t[:-1]
    return t.rstrip(" ,.;:") + ell


_SECTION = re.compile(r"^(\d+|[IVXLC]+)\.?$")


def layout(work, w, lines, marks=None):
    """the work as pages: [(pos, chapter, rows)], a row ("L", x, text, None) or ("I", x, caption, picture file),
    which takes two rows (the second EMPTY); pos: the page's first character in the work's text. marks: a list for
    the contents' places, (pos, kind, title): "H" a chapter, "S" a numbered section ("1", "IV": a story's parts)"""
    pages = []
    rows, poss = [], []
    st = {"chapter": "", "page_chapter": ""}

    def new_page():
        while rows and rows[-1] == EMPTY:
            rows.pop()
            poss.pop()
        if rows:
            pages.append((poss[0], st["page_chapter"], list(rows)))
        rows.clear()
        poss.clear()

    def put(new, pos, keep=1):
        """rows onto the page, a new page when they don't fit (keep: how many rows must go together)"""
        for i, r in enumerate(new):
            if len(rows) + (keep if i == 0 else 1) > lines:
                new_page()
            if r == EMPTY and (not rows or rows[-1] == EMPTY):
                continue                # no empty row at a page's top, nor two together
            if not rows:
                st["page_chapter"] = st["chapter"]
            rows.append(r)
            poss.append(pos)

    def centred(t):
        return [("L", max(0, (w - width(s)) // 2), s, None) for _x, s, _o in wrap(t, w)]

    pos = 0
    text_on_page = False                # a chapter's heading starts a page, unless the page has only headings
    for kind, t, extra in work.blocks:
        text = book_text(t)
        if kind in ("H", "h"):
            text = text.replace(PLAINTEXT, PLAINTEXT + BOLDON)     # a heading's italics end in bold
        if not rows:
            text_on_page = False
        if kind in ("T", "Q", "P"):
            text_on_page = True
        if kind == "H":
            if text_on_page:
                new_page()
            plain = t.replace(ITALICON, "").replace(PLAINTEXT, "").replace(BOLDON, "")
            st["chapter"] = _text.field(plain, 40)
            if marks is not None:
                marks.append((pos, "H", plain))
            hl = centred(BOLDON + text)
            put(hl + [EMPTY], pos, keep=len(hl) + 1)
        elif kind == "h":
            hl = centred(BOLDON + text)
            put([EMPTY] + hl + [EMPTY], pos, keep=len(hl) + 4)      # and two lines of what follows
        elif kind == "C":
            if marks is not None and _SECTION.match(t.strip()):
                marks.append((pos, "S", t.strip().rstrip(".")))
            cl = centred(text)
            put([EMPTY] + cl + [EMPTY], pos, keep=len(cl) + 4)
        elif kind == "B":
            put([EMPTY], pos)
        elif kind == "P":
            cap = fit(text or "A picture: click to see it", w - 32)
            put([("I", max(0, (w - width(cap)) // 2), cap, (extra, text)), EMPTY], pos, keep=2)
        else:
            margin = QUOTE if kind == "Q" else 0
            pl = wrap(text, w - margin, INDENT)
            for i, (x, s, off) in enumerate(pl):
                # a paragraph's first two lines together, and its last two: no line alone at a page's top or end
                keep = 2 if (i == 0 and len(pl) > 1) or i == len(pl) - 2 else 1
                put([("L", margin + x, s, None)], pos + off, keep=keep)
        pos += len(text) + 1
    new_page()
    return pages


# --- the library ------------------------------------------------------------------------------------------------

class Library:
    """server/books.toml's works, their downloads in the SQLite file, their layouts as asked for"""

    def __init__(self, toml_path, db_path):
        self.entries = []
        if os.path.exists(toml_path):
            with open(toml_path, "rb") as f:
                self.entries = tomllib.load(f).get("book", [])
        seen = {}
        for e in list(self.entries):    # (the app's numbers: 16 bits, app_id; two the same: the second left out)
            k = app_id(e.get("id", 0))
            if k in seen:
                print(f"books.toml: {e.get('id')} left out: the app would take it for {seen[k]} (both {k})",
                      file=sys.stderr)
                self.entries.remove(e)
            else:
                seen[k] = e.get("id")
        self.dir = os.path.dirname(toml_path)
        self.db_path = db_path
        self.lock = threading.Lock()
        self.works = {}                 # id -> (Work, meta)
        self.briefs = {}                # id -> {title, author, key}: the list's, from the RDF alone
        self.layouts = {}               # (id, w, lines) -> pages

    def _row(self, bid):
        if not os.path.exists(self.db_path):
            return None
        with sqlite3.connect(self.db_path) as db:
            return db.execute("SELECT epub, rdf FROM books WHERE id = ?", (bid,)).fetchone()

    def real(self, aid):
        """the work's PG number from the app's (app_id: the same, under 65536)"""
        for e in self.entries:
            if app_id(e.get("id", 0)) == aid:
                return e["id"]
        return aid

    def entry(self, bid):
        for e in self.entries:
            if e.get("id") == bid:
                return e
        return None

    def brief(self, bid):
        """{title, author, key} without laying out the EPUB, or None: one not fetched (yet). The key sorts by the
        author's last name ("Lovecraft, H. P.", or books.toml's sort =), then the year first published (a series
        read in the order it was written: books.toml's year = where the EPUB doesn't tell; none: after the
        author's dated works), then the title without its article"""
        with self.lock:
            if bid in self.briefs:
                return self.briefs[bid]
        e = self.entry(bid)
        if not e or not os.path.exists(self.db_path):
            return None
        with sqlite3.connect(self.db_path) as db:
            row = db.execute("SELECT rdf, epub FROM books WHERE id = ?", (bid,)).fetchone()
        if not row:
            return None
        meta = read_rdf(row[0] or b"")
        year = e.get("year") or (guess_source(epub_note(row[1]))[0] if row[1] else None)
        title = e.get("title") or title_case(meta["title"])
        author = e.get("author") or meta["author"]
        key = ((e.get("sort") or meta["sort"] or author).lower(), year or 9999,
               re.sub(r"^(the|a|an) ", "", title.lower()))
        b = {"title": title, "author": author, "key": key, "by": key[0],
             "tkey": (re.sub(r"^(the|a|an) ", "", title.lower()), key[0], key[1])}
        with self.lock:
            self.briefs[bid] = b
        return b

    def ordered(self):
        """[(id, brief)] of the works fetched, by author, year and title"""
        got = [(e.get("id"), self.brief(e.get("id"))) for e in self.entries]
        return sorted(((bid, b) for bid, b in got if b), key=lambda x: x[1]["key"])

    def work(self, bid):
        """(Work, {title, author, year, source, synopsis, minutes, cover}) or None: one the library hasn't (yet)"""
        with self.lock:
            if bid in self.works:
                self.works[bid] = self.works.pop(bid)        # (the most recently read last: kept longest)
                return self.works[bid]
        e = self.entry(bid)
        row = self._row(bid) if e else None
        if not row:
            return None
        epub, rdf = row
        w = read_epub(epub)
        meta = read_rdf(rdf or b"")
        year, source = guess_source(epub_note(epub))
        cover = None
        if e.get("cover"):
            cover = ("file", os.path.join(self.dir, e["cover"]))
        elif w.cover and not w.cover.endswith("-cover.png"):        # PG's own made-up cover: none
            cover = ("epub", w.cover)
        m = {"title": e.get("title") or title_case(meta["title"]), "author": e.get("author") or meta["author"],
             "year": e.get("year", year), "source": e.get("source", source),
             "synopsis": e.get("synopsis") or meta["summary"],
             "minutes": max(1, round(w.words / WPM)), "cover": cover, "epub": epub}
        with self.lock:
            self.works[bid] = (w, m)
            if len(self.works) > KEEP_WORKS:
                self.works.pop(next(iter(self.works)))
        return w, m

    def _laid(self, bid, w, lines):
        """(pages, marks) for the layout, or None"""
        key = (bid, w, lines) + font_key()
        with self.lock:
            if key in self.layouts:
                self.layouts[key] = self.layouts.pop(key)
                return self.layouts[key]
        got = self.work(bid)
        if not got:
            return None
        marks = []
        laid = (layout(got[0], w, lines, marks), marks)
        with self.lock:
            self.layouts[key] = laid
            if len(self.layouts) > KEEP_LAYOUTS:
                self.layouts.pop(next(iter(self.layouts)))
        return laid

    def pages(self, bid, w, lines):
        laid = self._laid(bid, w, lines)
        return laid[0] if laid else None

    def contents(self, bid, w, lines):
        """[(page, title)]: the chapters, each where it starts; a work of one chapter or none (a story), its
        numbered sections ("Section 4") after it"""
        laid = self._laid(bid, w, lines)
        if not laid:
            return None
        pages, marks = laid
        chapters = [m for m in marks if m[1] == "H"]
        if len(chapters) <= 1:
            chapters += [(p, "S", f"Section {t}") for p, k, t in marks if k == "S"]
        return [(page_of(pages, pos), title) for pos, _k, title in chapters]

    def prepared(self, bid, which):
        """the picture is a cover of our own (books.toml's cover =): art made for the screen, its contrast left as
        it is"""
        e = self.entry(bid)
        return which == "cover" and bool(e and e.get("cover"))

    def image(self, bid, which):
        """a picture's bytes: "cover" or a file in the EPUB"""
        got = self.work(bid)
        if not got:
            raise ValueError("no such work")
        m = got[1]
        if which == "cover":
            if not m["cover"]:
                raise ValueError("no cover")
            kind, where = m["cover"]
            if kind == "file":
                with open(where, "rb") as f:
                    return f.read()
            which = where
        return zipfile.ZipFile(io.BytesIO(m["epub"])).read(which)


def app_id(bid):
    """a work's number as the app has it: 16 bits (PG's go past 65535: Library.real gives them back)"""
    return bid & 0xFFFF


def authors(library):
    """[(sort key, name, works)]: the library's authors, by their sort key (an author's number in a list request is
    1 + its place here)"""
    got = {}
    for _bid, b in library.ordered():
        name, n = got.get(b["by"], (b["author"], 0))
        got[b["by"]] = (name, n + 1)
    return [(k, name, n) for k, (name, n) in sorted(got.items())]


def letters(keys):
    """J|<a>|<b>|...|<z>: where the first of a sorted list's keys starting with each letter (or a later one) is, for
    the app's jump to a letter (len(keys): none)"""
    return record("J", *(bisect.bisect_left([k[:1] for k in keys], c) for c in "abcdefghijklmnopqrstuvwxyz"))


def authors_response(library):
    """LIST|<authors>|0, J|..: where each letter's authors start (letters()), then W|0|All authors|<works>, then
    W|<n>|name|<works> each (the list's rows, as the works' are: the app shows them the same way)"""
    got = authors(library)
    out = [record("LIST", len(got), 0), letters([k for k, _n, _c in got]),
           record("W", 0, "All authors", len(library.ordered()))]
    for n, (_k, name, count) in enumerate(got, 1):
        out.append(record("W", n, _text.ascii_text(name), count))
    return "\n".join(out) + "\n"


def list_response(library, start, n, by_title=False, author=0, ids=None, room=None):
    """LIST|<works>|<start>, then W|id|title|author for up to n of them from start (as many as fit in room bytes),
    by author, year and title, or by title (by_title); only author's (its number: authors()), or only those in
    ids (the shelf's). A window of a longer list has a row to move on: W|0|Earlier works...|<start> before it,
    W|0|More works...|<start> after it (ASCII: the list is the system font's). The library's (not the shelf's) has
    J|.. after LIST: where each letter's works start in the whole list (letters()), by title or by the author's
    last name, as it's sorted"""
    room = room or LIST_BYTES
    works = library.ordered()
    if ids is not None:
        works = [w for w in works if w[0] in ids]
    elif author:
        got = authors(library)
        by = got[author - 1][0] if author <= len(got) else None
        works = [w for w in works if w[1]["by"] == by]
    if by_title:
        works = sorted(works, key=lambda w: w[1]["tkey"])
    start = min(start, max(len(works) - 1, 0))
    out = [record("LIST", len(works), start)]
    if ids is None and works:
        out.append(letters([w[1]["tkey"][0] if by_title else w[1]["by"] for w in works]))
    if start:
        out.append(record("W", 0, "Earlier works...", max(0, start - n)))
    used = sum(len(r) + 1 for r in out) + 30           # (30: a "More works..." row)
    end = start
    for bid, b in works[start:start + n]:
        r = record("W", app_id(bid), _text.ascii_text(b["title"]), _text.ascii_text(b["author"]))
        if used + len(r) + 1 > room:
            break
        out.append(r)
        used += len(r) + 1
        end += 1
    if end < len(works):
        out.append(record("W", 0, "More works...", end))
    return "\n".join(out) + "\n"


def info_response(library, bid, w, lines, name_picture=None):
    """BOOK|id|title|author|year|minutes|source|cover, then S|x|line: the synopsis in the reading font, at most
    lines of it (the last cut with an ellipsis)"""
    got = library.work(bid)
    if not got:
        return record("ERR", "That book isn't in the library") + "\n"
    m = got[1]
    cover = name_picture(f"book:{bid}:cover") if m["cover"] and name_picture else ""
    out = [record("BOOK", app_id(bid), _text.ascii_text(m["title"]), _text.ascii_text(m["author"]), m["year"] or "",
                  m["minutes"], _text.ascii_text(m["source"] or ""), cover)]
    syn = [(x, t) for x, t, _o in wrap(book_text(m["synopsis"]), w)]
    if len(syn) > lines:
        syn = syn[:lines]
        x, last = syn[-1]
        syn[-1] = (x, fit(last, w - x, cut=True))
    for x, t in syn:
        out.append(record("S", x, t))
    return "\n".join(out) + "\n"


def contents_response(library, bid, w, lines):
    """TOC|<places>|<pages>, then CH|<page>|<title> each (ASCII: the list is the system font's), in order"""
    got = library.contents(bid, w, lines)
    if got is None:
        return record("ERR", "That book isn't in the library") + "\n"
    got = got[:MAX_LIST]
    out = [record("TOC", len(got), len(library.pages(bid, w, lines)))]
    for page, title in got:
        out.append(record("CH", page, _text.field(_text.ascii_text(title), 48)))
    return "\n".join(out) + "\n"


MAX_MARKS = 64


def plain(t):
    """a laid-out row back to ASCII: its styles dropped, the font's own characters spelled (the lists' system
    font)"""
    back = font().back
    return _text.ascii_text("".join(back.get(c, c) for c in t if c not in STYLES))


def page_of(pages, pos):
    """the page (from 1) with the character pos on it"""
    page = 1
    for i, (p, _c, _r) in enumerate(pages):
        if p <= pos:
            page = i + 1
    return page


def marks_response(library, bid, w, lines, at):
    """MARKS|<n>|<pages>, then M|<pos>|<page>|<chapter>|<words> for each place in at (the characters the app
    keeps: bookmarks still right when the book's laid out another way), in the order given: the page it's on,
    its chapter and the page's first words (ASCII: the list is the system font's)"""
    pages = library.pages(bid, w, lines)
    if pages is None:
        return record("ERR", "That book isn't in the library") + "\n"
    at = at[:MAX_MARKS]
    out = [record("MARKS", len(at), len(pages))]
    for pos in at:
        page = page_of(pages, pos)
        _p, chapter, rows = pages[page - 1]
        words = " ".join(plain(t) for kind, _x, t, _e in rows if kind == "L" and t)
        out.append(record("M", pos, page, _text.field(_text.ascii_text(chapter), 32), _text.field(words, 60)))
    return "\n".join(out) + "\n"


def page_response(library, bid, w, lines, page=None, pos=None, name_picture=None):
    pages = library.pages(bid, w, lines)
    if pages is None:
        return record("ERR", "That book isn't in the library") + "\n"
    if pos is not None:
        page = page_of(pages, pos)
    page = max(1, min(len(pages), page or 1))
    p, chapter, rows = pages[page - 1]
    out = [record("PAGE", page, len(pages), p, book_text(chapter))]
    for kind, x, t, extra in rows:
        if kind == "I":                     # (the button's label, then the caption as it is: none, maybe)
            pid = name_picture(f"book:{bid}:{extra[0]}") if name_picture else ""
            out.append(record("I", pid, x, t, extra[1]))
        else:
            out.append(record("L", x if t else "", t))
    return "\n".join(out) + "\n"
