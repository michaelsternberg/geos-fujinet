"""A Reader post printed with its pictures: drawn here as the printer's graphics, for a GEOS printer driver's
PrintBuffer (apps/reader/print.c; the Reader's text printing needs none of this).

    GET /v1/reader/printout?id=<id>&key=<key>&page=<n>&max=2000&pics=1&cols=46&w=80&h=94&<query>

page: the app's page of the post (0: all of it); max, pics, cols: the app's own for /v1/reader/post, so that its
page n is the one it shows. w, h: the driver's sheet in cards and card rows (GetDimensions: FujiNet Epson's 80 x
94, 640 x 752 dots, 80 a inch across and 72 down).

    PRINT|<sheets>\\n  then each sheet's h rows: a row of w cards (8 bytes a card, its lines top first, a set bit
                      black, as PrintBuffer takes it) packed (PackBits: n 0-127, n+1 bytes as they are; n 129-255,
                      the next byte 257-n times)
    ERR|<message>\\n

The text is DejaVu's (Sans, Bold, Sans Mono for code) at 11 dots, drawn without greys: the dots' 80 x 72 make it a
ninth taller than on a screen, as GEOS's own printing is. Pictures are picture.py's, dithered for the dots' shape,
a pixel a dot at most. Without Pillow or the fonts there's no printout (available()).
"""

import os

from . import picture, reader
from .text import record

FONT_DIRS = ["/usr/share/fonts/truetype/dejavu", "/usr/share/fonts/dejavu", "/usr/local/share/fonts"]
FONTS = {"text": ("DejaVuSans.ttf", 11), "bold": ("DejaVuSans-Bold.ttf", 11), "head": ("DejaVuSans-Bold.ttf", 13),
         "title": ("DejaVuSans-Bold.ttf", 16), "small": ("DejaVuSans.ttf", 10), "code": ("DejaVuSansMono.ttf", 10)}
MARGIN_X, MARGIN_Y = 40, 24        # dots: half an inch, a third
PAR = 900                          # a dot's width / height x 1000: 1/80" by 1/72"
MAX_SHEETS = 40
_fonts = {}


def _font_path(name):
    for d in FONT_DIRS:
        p = os.path.join(d, name)
        if os.path.exists(p):
            return p
    return None


def available():
    return picture.available() and all(_font_path(f) for f, _ in FONTS.values())


def font(kind):
    if kind not in _fonts:
        from PIL import ImageFont
        name, size = FONTS[kind]
        _fonts[kind] = ImageFont.truetype(_font_path(name), size)
    return _fonts[kind]


def wrap(text, f, width):
    """text in lines that fit width dots (a word too long for one cut where it must)"""
    lines, line = [], ""
    for word in text.split():
        t = f"{line} {word}" if line else word
        if f.getlength(t) <= width:
            line = t
            continue
        if line:
            lines.append(line)
        while f.getlength(word) > width:
            k = len(word) - 1
            while k > 1 and f.getlength(word[:k]) > width:
                k -= 1
            lines.append(word[:k])
            word = word[k:]
        line = word
    if line:
        lines.append(line)
    return lines


class Sheets:
    """the sheets drawn, top to bottom: text lines and pictures, a new sheet when the next doesn't fit"""

    def __init__(self, w, h):
        from PIL import Image, ImageDraw
        self.Image, self.ImageDraw = Image, ImageDraw
        self.w, self.h = w, h
        self.sheets = []
        self.y = self.h            # (no sheet yet)
        self.gap = 0               # space owed before what comes next (none at a sheet's top)

    def _new(self):
        if len(self.sheets) >= MAX_SHEETS:
            raise OverflowError
        im = self.Image.new("1", (self.w, self.h), 1)
        self.sheets.append(im)
        self.draw = self.ImageDraw.Draw(im)
        self.draw.fontmode = "1"
        self.y, self.gap = MARGIN_Y, 0

    def room(self, height):
        """the y where something height tall goes (on a new sheet if it doesn't fit this one)"""
        if self.y + self.gap + height > self.h - MARGIN_Y:
            self._new()
        self.y += self.gap
        self.gap = 0
        y = self.y
        self.y += height
        return y

    def left(self, gap=0):
        """the dots left on this sheet below what's drawn, gap dots down (0: there's no sheet)"""
        return max(0, self.h - MARGIN_Y - self.y - max(self.gap, gap)) if self.sheets else 0

    def space(self, dots):
        self.gap = max(self.gap, dots)

    def text(self, s, kind="text", x=MARGIN_X, step=None):
        f = font(kind)
        asc, desc = f.getmetrics()
        y = self.room(step or asc + desc + 3)
        self.draw.text((x, y), s, font=f, fill=0)

    def para(self, s, kind="text", indent=0):
        """a paragraph wrapped; a list item ("- ...") with a bullet, its lines under its text"""
        f = font(kind)
        x, width = MARGIN_X + indent, self.w - 2 * MARGIN_X - indent
        bullet = s.startswith("- ")
        if bullet:
            s, hang = s[2:], int(f.getlength("•  "))
            lines = wrap(s, f, width - hang)
            for n, line in enumerate(lines):
                self.text(("•  " if n == 0 else "") + line, kind, x if n == 0 else x + hang)
        else:
            for line in wrap(s, f, width):
                self.text(line, kind, x)

    def rule(self):
        y = self.room(1)
        self.draw.line((MARGIN_X, y, self.w - MARGIN_X - 1, y), fill=0)

    def picture(self, rows, pw, ph):
        y = self.room(ph)
        x = MARGIN_X + (self.w - 2 * MARGIN_X - pw) // 2
        im = self.Image.frombytes("L", (pw, ph), bytes(v * 255 for line in rows for v in line[:pw]))
        self.sheets[-1].paste(im.convert("1"), (x, y))

    def code_cols(self):
        return int((self.w - 2 * MARGIN_X) // font("code").getlength("M"))

    def rows(self):
        """each sheet's card rows packed (packbits), for PrintBuffer"""
        out = bytearray()
        cards = self.w // 8
        for im in self.sheets:
            data = bytes(b ^ 0xff for b in im.tobytes())      # (Pillow's "1": a set bit white)
            for r in range(self.h // 8):
                row = bytearray()
                for c in range(cards):
                    row += bytes(data[(r * 8 + k) * cards + c] for k in range(8))
                out += packbits(row)
        return bytes(out)


def packbits(data):
    """PackBits: runs of 3 or more as 257-n and the byte, the rest n-1 and n bytes (128 at most each)"""
    out, i, lit = bytearray(), 0, bytearray()

    def flush():
        while lit:
            k = min(len(lit), 128)
            out.append(k - 1)
            out.extend(lit[:k])
            del lit[:k]

    while i < len(data):
        j = i
        while j < len(data) and j - i < 128 and data[j] == data[i]:
            j += 1
        if j - i >= 3:
            flush()
            out += bytes([257 - (j - i), data[i]])
        else:
            lit += data[i:j]
        i = j
    flush()
    return bytes(out)


def unpackbits(data, size):
    """(for the tests) the bytes packbits() packed, size of them"""
    out, i = bytearray(), 0
    while len(out) < size:
        n = data[i]
        if n < 128:
            out += data[i + 1:i + 2 + n]
            i += 2 + n
        elif n > 128:
            out += bytes([data[i + 1]]) * (257 - n)
            i += 2
        else:
            i += 1
    return bytes(out), i


def printout_response(fetch_feed, registry, fid, key, s, page, most, pics, cols, w, h, fetch_picture, now=None):
    """the answer to /v1/reader/printout (bytes); fetch_picture(url) -> an image's bytes"""
    if not available():
        return b"ERR|No printing with pictures on this server\n"
    it = reader.post_item(fetch_feed, registry, fid, key)
    if isinstance(it, str):
        return it.encode("latin-1", "replace")
    lang = s["lang"]
    paras = reader.post_paragraphs(it)
    book, owner = reader.post_book(paras, lang, s["charset"], most, pics, cols)
    if page:
        page = max(1, min(page, len(book)))
        wanted = {n for n in owner[page - 1] if n is not None}
    else:
        wanted = set(range(len(paras)))
    sheets = Sheets(max(8, min(160, w)) * 8, max(16, min(200, h)) * 8)
    name = reader.feed_name(fetch_feed, registry, fid)
    when = reader.when_text(it, s, now)
    try:
        for line in wrap(reader.html.unescape(it["title"]), font("title"), sheets.w - 2 * MARGIN_X):
            sheets.text(line, "title")
        sheets.space(2)
        meta = ", ".join(t for t in (name, when) if t)
        if page and len(book) > 1:
            meta += f", page {page} of {len(book)}"
        sheets.text(meta, "small")
        sheets.space(2)
        sheets.rule()
        sheets.space(10)
        ccols = sheets.code_cols()
        for n, (kind, text) in enumerate(paras):
            if n not in wanted:
                continue
            if kind == "P":
                # half a sheet at most; smaller, to fit what's left of this one, if that's a third of a sheet
                most = (sheets.h - 2 * MARGIN_Y) // 2
                if sheets.left(4) >= most * 2 // 3:
                    most = min(most, sheets.left(4))
                try:
                    pw, ph, rows = picture.dithered(fetch_picture(text), sheets.w - 2 * MARGIN_X, most, PAR,
                                                    grow=False)
                except Exception:       # a picture that can't be had (gone, not an image): left out
                    continue
                sheets.space(4)
                sheets.picture(rows, pw, ph)
                sheets.space(10)
            elif kind == "C":
                sheets.space(2)
                for t in reader.code_lines(text, ccols, lang, None):
                    sheets.text(t, "code", step=12)
                sheets.space(10)
            elif kind == "G":
                for k, t in reader.table_lines(*text, ccols, lang, None):
                    if k == "C":
                        sheets.text(t, "code", step=12)
                    else:
                        sheets.para(t)
                        sheets.space(4)
                sheets.space(10)
            elif kind == "H":
                sheets.space(14)
                sheets.para(text, "head")
                sheets.space(6)
            else:
                sheets.para(text)
                sheets.space(8)
    except OverflowError:       # MAX_SHEETS: the rest left out
        pass
    return (record("PRINT", len(sheets.sheets)) + "\n").encode() + sheets.rows()
