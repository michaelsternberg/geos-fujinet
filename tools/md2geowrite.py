#!/usr/bin/python3
"""md2geowrite: a Markdown file as a geoWrite document (a .cvt), with its pictures.

    tools/md2geowrite.py FILE.md [-o OUT.cvt] [--name "GEOS NAME"] [--narrow]

A Markdown file made into a geoWrite 2.1 document, a convert file (.cvt) for GEOS: for geos-tnfsd's folder (drive
B), the GEOS Store, or CVT Install.

Headings (University, bold), paragraphs (Roma 12), **bold**, *italic*, lists (-, *, +, 1.) and task lists
(- [ ], - [x]) with a hanging indent, > quotes (indented, italic), code blocks and `code` in Commodore 10,
monospaced (`code` in a heading: in the heading's font); links as their text. Tables (GitHub's | a | b |): a row
a paragraph, its cells at tab stops fitted to the widest of each column, the header bold and underlined; a last
column too wide for the line wraps under itself (a hanging indent, as a list's); a table that can't be set so (more
than 9 columns, a ruler's 8 tabs, or too little room left for the last) in Commodore 10 with + - | lines round it,
its columns narrowed and their cells wrapped to fit. Letters outside ASCII are spelled
in ASCII.

Images on a line of their own (![alt](file), [![alt](file)](link), <img src=file width=...>) are pictures: as
wide on the 6" line as on a Markdown page in a browser (GitHub's 830-pixel column; an <img>'s width or height
if it has one), no wider than the line nor taller than a page, grey, dithered (Atkinson's) and centred. A tall
one is in strips one under the other (geoWrite's pictures are 144 lines at most). A remote or missing image,
or a picture past geoWrite's 63, is its alt text in brackets. Needs Pillow. Printing a picture past the line's
first 3" needs the Atari geoWrite with its picture printing fixed (geowrite-atari, drawPrintedPicture);
--narrow keeps pictures within them, at the left margin, for the one before.

The document is geoWrite 2.1's ("Write Image V2.0"): a VLIR file, a record a page (0-60), each page's text with
its escapes: $10 a picture (its width in bytes, height, record: 64-126; the record its width, height, bitmap
and colours, compacted), $11 a ruler (margins, tabs, paragraph indent, alignment), $17 a font (ID and size, style), $0D a
paragraph's end, $0C a page's end and $00 the document's. The tool lays out the lines with the fonts' own widths
(FONT_WIDTHS: University, California, Roma and Commodore's, the fonts on GEOS_FUJINET_130XE.ATR, from
tools/mkfontwidths.py) to put the page breaks where geoWrite would. A code block's line longer than 57 characters wraps.
"""

import argparse
import os
import re
import sys
import time
import unicodedata

UNIVERSITY, CALIFORNIA, ROMA, COMMODORE = 1, 2, 3, 26

BOLD, ITALIC, UNDERLINE = 0x40, 0x10, 0x80
INLINE_CODE = 0x100         # a run's style bit (not geoWrite's): `code`, in CODE's font
ESC_RULER, NEWCARDSET, CR, PAGE_BREAK = 0x11, 0x17, 0x0D, 0x0C
ESC_GRAPHICS = 0x10         # a picture: its width (bytes), height (pixels, 2 bytes), record (64-126)

RIGHT = 479                 # the right margin (pixels from the left one): a 6" line, geoWrite's own
PAGE = 752                  # a page's height in pixels (the document's header, as geoWrite writes it)
SPARE = 24                  # left free at a page's foot, for a line geoWrite wraps where the tool didn't
LEFT, CENTER = 0x10, 0x11   # a ruler's alignment byte (bit 4 as geoWrite sets it)
INDENT = 20                 # a list level's indent
LEADING = 2                 # geoWrite's lines: the font's height and 2 (Roma 12's 14 apart, University 18's 20)

BODY = (ROMA, 12)
HEADING = {1: (UNIVERSITY, 18), 2: (UNIVERSITY, 14), 3: (UNIVERSITY, 12)}
CODE = (COMMODORE, 10)          # every character 8 pixels wide

APP_DATA, VLIR = 7, 1
CLASS = b"Write Image V2.0"
PARENT = b"geoWrite    V2.1"
# geoWrite's document icon (a page with lines on it), as geoWrite gives its documents
ICON = bytes([
    0xff, 0xff, 0xff, 0x80, 0x00, 0x01, 0x8f, 0xff, 0x01, 0x88, 0x01, 0x01, 0x8b, 0xff, 0xc1, 0x8a, 0x00, 0x41, 0x8a,
    0xff, 0xf1, 0x8a, 0x80, 0x11, 0x8a, 0x8e, 0x11, 0x8a, 0x80, 0x11, 0x8a, 0xbf, 0x91, 0x8a, 0x80, 0x11, 0x8a, 0x9f,
    0x11, 0x8a, 0x80, 0x11, 0x8a, 0xbf, 0x91, 0x8e, 0x80, 0x11, 0x82, 0xbf, 0x91, 0x83, 0x80, 0x11, 0x80, 0x80, 0x11,
    0x80, 0xff, 0xf1, 0xff, 0xff, 0xff])
PAGES = 61                  # records 0-60: the pages (61, 62: header and footer)
PICTURES = range(64, 127)   # the pictures' records


# --- fonts ---

# (font ID, size): the widths of characters 32-127, tools/mkfontwidths.py's (test_md2geowrite checks them)
FONT_WIDTHS = {
    (1, 6): bytes.fromhex("030204060406060203030604030402050403040404040404040402030304030405050504050404050502030504060505"
                           "050505040405060604040403060304070304040304040304040203040206040404040304030404060404040402040507"),
    (1, 10): bytes.fromhex("040204080609080204040606030502050603060607060606060602030406040608060606060505060602060605080606"
                            "060606060606060a0606060305030407020505050505050505030405030805050505050504050608060505040204060a"),
    (1, 12): bytes.fromhex("040204080608090204040706030602060703070708070707070702030506050709080707070606070702070706080707"
                            "070707070807080a0606060306030408020606060606050606030406030a0606060606060506060a060606040204070a"),
    (1, 14): bytes.fromhex("04020508060a0a020404080803070206080308080808080808080203050805070b0a08080807070908020808070a0909"
                            "0809090808090a0c0808080406040609020708070808050807030408030c0708080807070607080a080807040204080c"),
    (1, 18): bytes.fromhex("0602050b080b0d020505090a030902070a040a0a0b0a0a0a0a090203060906090d0c0a0a0a08080a0a02090a080d0a0b"
                            "0a0c0b0a0b0a0c100a0a09040804060c020808080808080808030608030e08080808080807080a0e080a08050205090f"),
    (1, 24): bytes.fromhex("0702060f0a0f100206060f0a040b020a0d040d0d0f0d0d0d0d0d0204080b080c10100d0d0d0b0b0d0d020d0e0b100d0e"
                            "0c0e0d0d0e0d0e140c0c0b050a050710020b0b0b0b0b090b0b04070a04120b0b0b0b0a0b090b0c120b0c0b0602060d14"),
    (2, 10): bytes.fromhex("03030407060807030404040603040304060306060606060606060303050505060a090708080707080803060706090808"
                            "070907070708090b07080703040304060306060506060506050203050208050606060405040506080606050403040500"),
    (2, 12): bytes.fromhex("03020407060a08030404040604050305070407070807070707070303060607070b0908090908080909030708070b090a"
                            "080a08080908090b090909030403040703070605060604060602030602080606060604050406060a070605050205050a"),
    (2, 14): bytes.fromhex("03020408060909030404060803050204060407070807070707070203070707070c0a08090908080909020609070a0909"
                            "080909080809080e0a0a080304030608020807060707050707020306020c0707070705060407060a060807040204070e"),
    (2, 18): bytes.fromhex("0503040b0a0f0d03050506090306030609060909090909090909030309080908110b0b0c0c0a0a0c0a03080d080e0b0e"
                            "0a0e0b0b0b0b0b100c0b0b050605070a05080a090a09070a09030509030d090a0a0a07080709090d0909080703070711"),
    (3, 9): bytes.fromhex("0302040606080803040405060204020405040505050505050505020205060504080806070706060708040507060a0807"
                           "060707050608080b0808060304040305030406040504040506030307040806050505040405050609060605040204040b"),
    (3, 12): bytes.fromhex("0402040606090a030404060603050204060606060606060606060303060506050b0a08080908080909050509070b0a09"
                            "0809090708090a0d0909080404040607030606050606040706030407040a0705060605060507060a070706060206050d"),
    (3, 18): bytes.fromhex("0503070b080e0d030505080904050306090808080908090809090304090909070f0e0b0d0c0a0a0d0c05070c0b0f0c0d"
                            "090d0b090b0c0d130d0d0b050605070903080908090807090b050509050f0a0909090706070a0a0e0909080802080713"),
    (3, 24): bytes.fromhex("0704070c0c1211040707090b040703080b090b0a0b0b0b0b0b0b03040c0a0c0913120f0f100e0d1112070a100e151111"
                            "0e11100c0f11121813110e060806070c040a0b0a0b0a080c0c05050c05130c0b0b0b0709080c0c120c0c090903090718"),
    (26, 10): bytes.fromhex("080808080808080808080808080808080808080808080808080808080808080808080808080808080808080808080808"
                             "080808080808080808080808080808080808080808080808080808080808080808080808080808080808080808080808"),
}


class Fonts:
    """The GEOS fonts' widths: width(text, (id, size), style)."""

    def __init__(self):
        self.widths = FONT_WIDTHS

    def width(self, text, font, style=0):
        w = self.widths[font]
        return sum(w[ord(c) - 32] + (1 if style & BOLD else 0) for c in text)


# --- text ---

SPELL = {"‘": "'", "’": "'", "“": '"', "”": '"', "–": "-", "—": "--", "…": "...",
         "→": "->", "←": "<-", " ": " ", "ß": "ss", "æ": "ae", "Æ": "AE", "ø": "o",
         "Ø": "O", "ł": "l", "Ł": "L", "°": " deg", "€": "EUR", "£": "GBP",
         "•": "-", "\t": " "}


def ascii_text(s):
    out = []
    for c in s:
        if c in SPELL:
            out.append(SPELL[c])
        elif 32 <= ord(c) < 127:
            out.append(c)
        else:
            d = unicodedata.normalize("NFKD", c).encode("ascii", "ignore").decode()
            out.append(d if d else "?")
    return "".join(out)


INLINE = re.compile(r"(\\.)|(`+)(.+?)\2|!\[([^\]]*)\]\([^)]*\)|\[([^\]]*)\]\([^)]*\)|(\*\*|__)|(\*|(?<![A-Za-z0-9])_|_(?![A-Za-z0-9]))")


def runs(text, base=0, code=INLINE_CODE):
    """Markdown inline text: [(text, style)], ASCII; `code`'s style has code (INLINE_CODE, or 0: as the text)."""
    out, style, pos = [], base, 0

    def put(s, st):
        s = ascii_text(s)
        if s:
            if out and out[-1][1] == st:
                out[-1] = (out[-1][0] + s, st)
            else:
                out.append((s, st))

    for m in INLINE.finditer(text):
        put(text[pos:m.start()], style)
        pos = m.end()
        if m.group(1):
            put(m.group(1)[1], style)
        elif m.group(2):
            put(m.group(3).strip(), style | code)
        elif m.group(4) is not None:
            put("[" + (m.group(4) or "picture") + "]", style)
        elif m.group(5) is not None:
            put(m.group(5), style)
        elif m.group(6):
            style ^= BOLD
        else:
            style ^= ITALIC
    put(text[pos:], style)
    return out


# --- Markdown: blocks ---

class Para:
    """A paragraph: its font, runs, margins (left: the lines after the first; first: the first's), prefix (a list's
    marker, then a tab to left), alignment; space: an empty line before it."""

    def __init__(self, font, rs, left=0, first=None, prefix="", align=LEFT, space=False, keep=False, tabs=None):
        self.font, self.runs, self.left = font, rs, left
        self.first = left if first is None else first
        self.prefix, self.align, self.space, self.keep = prefix, align, space, keep
        self.tabs = tabs                        # a table's row: its tab stops (its cells after tabs)
        self.hang = None                        # (and its last cell's runs, wrapping under itself from left)
        self.pic = None                         # a picture: its Pictures (strips), top first
        self.right = RIGHT                      # (a --narrow picture: its width)


# --- pictures ---

COLUMN = 830                # a Markdown page's text column in a browser (GitHub's, CSS pixels): an image takes
                            # as much of the geoWrite line as of it, and no more than all of it
PIC_MAX_H = PAGE - SPARE - 2 * (BODY[1] + LEADING)     # a picture's height at most: a page's, less a line or two
STRIP = 144                 # a picture's height at most, as geoWrite pastes one (it reads only the height's low
                            # byte, too): a taller one is cut in strips of this many lines at most, a record each,
                            # their escapes one after another in one paragraph (geoWrite puts them one under the
                            # other with no gap; a paragraph's end after each would leave a line's space)
NARROW = 240                # --narrow: a picture's width at most, at the left margin. geoWrite prints a line as
                            # 80 bytes, the page's from the 10th; the Atari geoWrite before its picture fix
                            # (geowrite-atari, drawPrintedPicture) printed only bytes 0-39 of a picture right,
                            # so its first 240 pixels
STRIP_BYTES = 4096          # and a strip's record no bigger than this: printing a picture of 10K or more stopped
                            # geoWrite with "Error near $6DBF" or "$808A" (4K and 5.5K printed)
IMAGE = re.compile(r"!\[([^\]]*)\]\(\s*<?([^)\s>]+)>?(?:\s+[\"'(][^)]*)?\)")
LINKED = re.compile(r"\[\s*(!\[[^\]]*\]\([^)]*\))\s*\]\([^)]*\)")      # [![alt](img)](link): the image
HTML_IMG = re.compile(r"<img\b([^>]*)>", re.I)
ATTR = re.compile(r"""(\w+)\s*=\s*(?:"([^"]*)"|'([^']*)'|([^\s>]+))""")


class Picture:
    """An image as geoWrite keeps a picture: width in bytes (8 pixels), height in pixels (a multiple of 8, for
    the colour cards, STRIP at most), and its record: the width, the height, the bitmap compacted (BitmapUp's
    way), then a colour byte a card ($bf, GEOS's dark grey on light grey; geoWrite keeps but doesn't show them),
    compacted. rec: its record's number (from 64)."""

    def __init__(self, bits, cards, h):
        self.cards, self.h, self.rec = cards, h, None
        colours = bytes([0xBF]) * (cards * h // 8)
        self.record = bytes([cards]) + h.to_bytes(2, "little") + compact(bits) + compact(colours)


def compact(data):
    """GEOS's compacted bitmap: 1-127 n then a byte (n of it), 128+n then n bytes (n at most 91)."""
    out, i, lit = bytearray(), 0, bytearray()

    def flush():
        while lit:
            k = min(len(lit), 91)
            out.append(128 + k)
            out.extend(lit[:k])
            del lit[:k]

    while i < len(data):
        j = i
        while j < len(data) and j - i < 127 and data[j] == data[i]:
            j += 1
        if j - i >= 3 or (j - i == 2 and not lit):
            flush()
            out += bytes([j - i, data[i]])
        else:
            lit.extend(data[i:j])
        i = j
    flush()
    return bytes(out)


def atkinson(img):
    """Bill Atkinson's dither (the Macintosh's): 6/8 of each pixel's error spread to 6 neighbours, so light and
    dark areas stay clean and edges sharp. img: Pillow L. Rows of 0 (black) / 1 (white)."""
    w, h = img.size
    px = list(img.getdata())
    # each row has 2 spare cells at its end (x + 1, x + 2 past the right edge; x - 1 at x = 0 is the last), and two
    # spare rows below
    rows = [[float(v) for v in px[y * w:(y + 1) * w]] + [0.0, 0.0] for y in range(h)]
    rows += [[0.0] * (w + 2) for _ in range(2)]
    out = []
    for y in range(h):
        cur, n1, n2 = rows[y], rows[y + 1], rows[y + 2]
        line = bytearray(w)
        for x in range(w):
            v = cur[x]
            bit = 1 if v >= 128 else 0
            e = (v - 255 * bit) / 8
            line[x] = bit
            cur[x + 1] += e
            cur[x + 2] += e
            n1[x - 1] += e
            n1[x] += e
            n1[x + 1] += e
            n2[x] += e
        out.append(line)
    return out


def size_for(w, h, css_w=None, css_h=None, most=RIGHT):
    """The picture's size in geoWrite's pixels: the image's width in the Markdown's column (an <img>'s width or
    height if it has one, the image's own otherwise), as a share of RIGHT; no taller than PIC_MAX_H."""
    if css_w is None and css_h is not None:
        css_w = w * css_h / h
    cw = min(css_w if css_w else w, COLUMN)
    pw = max(8, min(most, round(cw * RIGHT / COLUMN)))
    ph = max(1, round(h * pw / w))
    if ph > PIC_MAX_H:
        pw, ph = max(8, round(pw * PIC_MAX_H / ph)), PIC_MAX_H
    return pw, ph


def picture(path, css_w=None, css_h=None, most=RIGHT):
    """An image file as Pictures (its strips, top first): on white (transparency), grey, scaled (size_for), sharpened a little, dithered
    (atkinson), centred in whole bytes, its height a multiple of 8."""
    try:
        from PIL import Image, ImageFilter, ImageOps
    except ImportError:
        raise SystemExit("md2geowrite: images need Pillow (pip install pillow, or apt install python3-pil)")
    im = ImageOps.exif_transpose(Image.open(path))
    if im.mode in ("RGBA", "LA", "P"):
        im = im.convert("RGBA")
        bg = Image.new("RGBA", im.size, (255, 255, 255, 255))
        im = Image.alpha_composite(bg, im)
    im = im.convert("L")
    pw, ph = size_for(im.width, im.height, css_w, css_h, most)
    im = im.resize((pw, ph), Image.LANCZOS)
    im = im.filter(ImageFilter.UnsharpMask(radius=1, percent=50, threshold=2))
    rows = atkinson(im)
    cards, h = (pw + 7) // 8, (ph + 7) // 8 * 8
    pad = (cards * 8 - pw) // 2
    bits = bytearray()
    for y in range(h):
        line = [1] * pad + list(rows[y]) + [1] * (cards * 8 - pw - pad) if y < ph else [1] * (cards * 8)
        for c in range(cards):
            b = 0
            for k in range(8):
                b = b << 1 | (1 - line[c * 8 + k])         # GEOS: a set bit is black
            bits.append(b)
    strips, y = [], 0
    while y < h:
        n = min(STRIP, h - y)
        while True:
            pic = Picture(bytes(bits[y * cards:(y + n) * cards]), cards, n)
            if len(pic.record) <= STRIP_BYTES or n == 8:
                break
            n -= 8
        strips.append(pic)
        y += n
    return strips


def pixels(v):
    """an <img>'s width or height: 640 or 640px (not 50%)"""
    m = re.fullmatch(r"\s*(\d+(?:\.\d+)?)\s*(?:px)?\s*", v or "")
    return float(m.group(1)) if m else None


def images_in(s):
    """A line that is only images ((linked) Markdown images, <img> tags): [(alt, src, css_w, css_h)], or None."""
    s = LINKED.sub(r"\1", s.strip())
    found, rest = [], s
    for m in IMAGE.finditer(s):
        found.append((m.start(), (m.group(1), m.group(2), None, None)))
    for m in HTML_IMG.finditer(s):
        a = {k.lower(): v1 or v2 or v3 for k, v1, v2, v3 in ATTR.findall(m.group(1))}
        if "src" in a:
            found.append((m.start(), (a.get("alt", ""), a["src"], pixels(a.get("width")), pixels(a.get("height")))))
    rest = HTML_IMG.sub("", IMAGE.sub("", s))
    rest = re.sub(r"</?(p|a|div|center)\b[^>]*>|<br\s*/?>", "", rest, flags=re.I)
    if not found or rest.strip():
        return None
    return [f for _, f in sorted(found)]


LIST = re.compile(r"^(\s*)([-*+]|\d+[.)])\s+(\[[ xX]\]\s+)?(.*)$")
TABLE_RULE = re.compile(r"^\s*\|?\s*:?-+:?\s*(\|\s*:?-+:?\s*)*\|?\s*$")
CELL_GAP = 12                   # between a table's columns (pixels)
LAST_MIN = 160                  # the least room for a table's last column, wrapping under itself
MONO = 8                        # Commodore 10's width
MONO_COLS = RIGHT // MONO       # characters across the page in it


def cells(line):
    """a table row's cells (their Markdown), | at its ends optional, \\| a | in a cell"""
    s = line.strip()
    if s.startswith("|"):
        s = s[1:]
    if s.endswith("|") and not s.endswith("\\|"):
        s = s[:-1]
    return [c.strip().replace("\\|", "|") for c in re.split(r"(?<!\\)\|", s)]


def table_at(lines, i):
    """a table starts at line i: a row with a | and the rule under it (| --- | :-: |)"""
    return i + 1 < len(lines) and "|" in lines[i] and "-" in lines[i + 1] and bool(TABLE_RULE.match(lines[i + 1])) \
        and len(cells(lines[i])) == len(cells(lines[i + 1]))


def table(fonts, rows, aligns):
    """a table's paragraphs: rows of cells at tab stops, or a monospaced block (it doesn't fit)"""
    n = len(rows[0])
    rows = [r[:n] + [""] * (n - len(r)) for r in rows]
    cell_runs = [[runs(c, BOLD | UNDERLINE if k == 0 else 0) for c in r] for k, r in enumerate(rows)]
    widths = [max(sum(fonts.width(t, CODE if st & INLINE_CODE else BODY, st & 0xff) for t, st in cr[c])
                  for cr in cell_runs) for c in range(n)]
    tabs, x = [], 0
    for w in widths[:-1]:
        x += w + CELL_GAP
        tabs.append(x)
    if n <= 9 and (x + widths[-1] <= RIGHT or n > 1 and x + LAST_MIN <= RIGHT):
        hang = x + widths[-1] > RIGHT           # (the last column wraps under itself)
        out = []
        for k, cr in enumerate(cell_runs):
            rs = []
            for c, r in enumerate(cr):
                if c:
                    rs.append(("\t", 0))
                rs.extend(r)
            p = Para(BODY, rs or [(" ", 0)], left=x if hang else 0, first=0, tabs=tabs, keep=k == 0)
            if hang:
                p.hang = cr[-1]
            out.append(p)
        return out
    return mono_table(rows, aligns)


def mono_table(rows, aligns):
    """a table as text in Commodore 10: + - | round it, the widest columns narrowed (cells wrapped) to fit"""
    text = [["".join(t for t, _ in runs(c, 0, 0)) for c in r] for r in rows]
    n = len(rows[0])
    widths = [max(1, max(len(r[c]) for r in text)) for c in range(n)]
    while sum(widths) + 3 * n + 1 > MONO_COLS and max(widths) > 3:
        widths[widths.index(max(widths))] -= 1
    rule = "+" + "+".join("-" * (w + 2) for w in widths) + "+"

    def wrap_cell(s, w):
        out, line = [], ""
        for word in s.split():
            while len(word) > w:                # (a word longer than the column: broken)
                if line:
                    out.append(line)
                    line = ""
                out.append(word[:w])
                word = word[w:]
            if not line:
                line = word
            elif len(line) + 1 + len(word) <= w:
                line += " " + word
            else:
                out.append(line)
                line = word
        return out + [line] if line or not out else out

    def lines_of(r):
        cols = [wrap_cell(c, w) for c, w in zip(r, widths)]
        out = []
        for y in range(max(len(c) for c in cols)):
            parts = []
            for c, (col, w) in enumerate(zip(cols, widths)):
                t = col[y] if y < len(col) else ""
                a = aligns[c] if c < len(aligns) else "l"
                parts.append(t.rjust(w) if a == "r" else t.center(w) if a == "c" else t.ljust(w))
            out.append("| " + " | ".join(parts) + " |")
        return out

    body = [lines_of(r) for r in text[1:]]
    out = [rule] + lines_of(text[0]) + [rule]
    wrapped = any(len(b) > 1 for b in body)
    for k, b in enumerate(body):
        out += b
        if wrapped and k + 1 < len(body):       # (rows of several lines: a rule between them)
            out.append(rule)
    out.append(rule)
    return [Para(CODE, [(t, 0)], keep=True) for t in out[:-1]] + [Para(CODE, [(out[-1], 0)])]


def parse(md, fonts=None, base=None, narrow=False):
    """The Markdown's paragraphs (Para). base: the folder its images' paths are from (None: images as their alt
    text); narrow: pictures NARROW wide at most, at the left margin."""
    fonts = fonts or Fonts()
    paras, lines, i = [], md.replace("\r\n", "\n").split("\n"), 0
    gap = False                                 # an empty line before the next block
    pics = 0

    def add(p):
        nonlocal gap
        p.space = p.space or gap
        gap = False
        paras.append(p)

    while i < len(lines):
        line = lines[i]
        s = line.strip()
        if not s:
            gap = bool(paras)
            i += 1
            continue
        if s.startswith("```") or s.startswith("~~~"):
            fence, i = s[:3], i + 1
            first = True
            while i < len(lines) and not lines[i].strip().startswith(fence):
                add(Para(CODE, [(ascii_text(lines[i].rstrip()) or " ", 0)], left=INDENT, space=first and gap))
                first = False
                i += 1
            i += 1
            gap = True
            continue
        m = re.match(r"^(#{1,6})\s+(.*?)\s*#*$", s)
        if m:
            level = min(len(m.group(1)), 3)
            add(Para(HEADING[level], runs(m.group(2), BOLD, 0), space=bool(paras), keep=True))
            gap = False
            i += 1
            continue
        if re.match(r"^([-*_])(\s*\1){2,}$", s):
            gap = True
            i += 1
            continue
        imgs = images_in(s)
        if imgs is not None:
            for alt, src, cw, ch in imgs:
                if base is None:
                    why = None
                elif re.match(r"^[a-z][a-z0-9+.-]*:", src, re.I):
                    why = "not a file here"
                elif not os.path.isfile(os.path.join(base, src)):
                    why = "not found"
                else:
                    strips = picture(os.path.join(base, src), cw, ch, NARROW if narrow else RIGHT)
                    why = f"more than {len(PICTURES)} pictures (a tall one is several)" \
                        if pics + len(strips) > len(PICTURES) else None
                    if not why:
                        pics += len(strips)
                        p = Para(BODY, [], align=CENTER)
                        p.pic = strips
                        if narrow:                      # (geoWrite centres a picture between the margins)
                            p.right = strips[0].cards * 8 - 1
                        add(p)
                        continue
                if why:
                    print(f"md2geowrite: {src}: {why}; its alt text instead", file=sys.stderr)
                add(Para(BODY, [("[" + ascii_text(alt or "picture") + "]", 0)], align=CENTER))
            i += 1
            continue
        if table_at(lines, i):
            rows = [cells(lines[i])]
            aligns = ["c" if c.startswith(":") and c.endswith(":") else "r" if c.endswith(":") else "l"
                      for c in cells(lines[i + 1])]
            i += 2
            while i < len(lines) and lines[i].strip() and "|" in lines[i]:
                rows.append(cells(lines[i]))
                i += 1
            first = True
            for p in table(fonts, rows, aligns):
                if first:
                    p.space = True
                    first = False
                add(p)
            gap = True
            continue
        m = LIST.match(line)
        if m:
            depth = len(m.group(1).expandtabs(4)) // 2
            mark = m.group(2)
            if m.group(3):
                mark = "[x]" if m.group(3)[1] in "xX" else "[  ]"
            elif mark in "-*+":
                mark = "-"
            text, i = [m.group(4)], i + 1
            while i < len(lines) and lines[i].strip() and lines[i].startswith(" ") and not LIST.match(lines[i]):
                text.append(lines[i].strip())
                i += 1
            first = depth * INDENT
            add(Para(BODY, runs(" ".join(text)), left=first + 28, first=first, prefix=mark))
            continue
        if s.startswith(">"):
            text = []
            while i < len(lines) and lines[i].strip().startswith(">"):
                text.append(lines[i].strip()[1:].strip())
                i += 1
            add(Para(BODY, runs(" ".join(text), ITALIC), left=INDENT))
            continue
        text = []
        while i < len(lines) and lines[i].strip() and not LIST.match(lines[i]) and not table_at(lines, i) \
                and not re.match(r"^(#{1,6}\s|```|~~~|>)", lines[i].strip()) and (not text or images_in(lines[i]) is None):
            text.append(lines[i].strip())
            i += 1
        add(Para(BODY, runs(" ".join(text))))
    return paras


# --- layout ---

def run_font(p, style):
    """a run's font and geoWrite style: `code` in CODE's"""
    return (CODE if style & INLINE_CODE else p.font), style & 0xff


def wrap(fonts, p):
    """A paragraph's lines (as geoWrite wraps them): how many."""
    if p.tabs is not None and p.hang is None:   # (a table's row: made to fit on one)
        return 1
    if p.hang is not None:                      # (its last cell from the left margin, wrapping there)
        p = Para(p.font, p.hang, left=p.left)
    words = []                                  # (text, style) pieces: words and the spaces after them
    for text, style in p.runs:
        for w in re.findall(r"\S+\s*|\s+", text):
            words.append((w, style))
    width = RIGHT - p.first
    x = max(fonts.width(p.prefix + " ", p.font), p.left - p.first) if p.prefix else 0
    n, empty = 1, True                          # lines; nothing on this one yet (but the prefix)
    for w, style in words:
        f, st = run_font(p, style)
        ww = fonts.width(w.rstrip(), f, st)
        if x + ww > width and not empty:
            n, width, x = n + 1, RIGHT - p.left, 0
        while x + ww > width:                   # a word longer than a line: broken
            n, ww, x = n + 1, ww - (width - x), 0
            width = RIGHT - p.left
        x += fonts.width(w, f, st)
        empty = False
    return n


def line(font):
    return font[1] + LEADING


def height(fonts, p):
    if p.pic:                                   # (and the line its paragraph's end leaves after it)
        return sum(pic.h for pic in p.pic) + line(p.font)
    return wrap(fonts, p) * line(p.font)


def paginate(fonts, paras):
    pages, page, used = [], [], 0
    room = PAGE - SPARE
    for k, p in enumerate(paras):
        h = height(fonts, p)
        gap = line(BODY) if p.space and page else 0
        need = h + gap
        if p.keep and k + 1 < len(paras):       # a heading kept with what follows it
            need += height(fonts, paras[k + 1]) + (line(BODY) if paras[k + 1].space else 0)
        if page and used + need > room:
            pages.append(page)
            page, used, gap = [], 0, 0
        page.append((p, gap > 0))
        used += h + gap
    if page:
        pages.append(page)
    return pages


# --- geoWrite's bytes ---

def ruler(left, first, right=RIGHT, tabs=(), align=LEFT):
    t = sorted(tabs)[:8]
    t += [right] * (8 - len(t))
    b = bytes([ESC_RULER]) + left.to_bytes(2, "little") + right.to_bytes(2, "little")
    for x in t:
        b += x.to_bytes(2, "little")
    return b + first.to_bytes(2, "little") + bytes([align, 0, 0, 0])


def cardset(font, style):
    fid, size = font
    return bytes([NEWCARDSET]) + ((fid << 6) | size).to_bytes(2, "little") + bytes([style])


def page_bytes(page, last):
    out = bytearray()
    cur_ruler, cur_font = None, None

    def font(f, style):
        nonlocal cur_font
        if (f, style) != cur_font:
            out.extend(cardset(f, style))
            cur_font = (f, style)

    for p, gap in page:
        if gap:
            font(BODY, 0)
            out.append(CR)
        r = ruler(p.left, p.first, p.right, tabs=p.tabs if p.tabs is not None else [p.left] if p.prefix else [],
                  align=p.align)
        if r != cur_ruler:
            out.extend(r)
            cur_ruler = r
        if p.pic:
            font(p.font, 0)
            for pic in p.pic:
                out.extend(bytes([ESC_GRAPHICS, pic.cards]) + pic.h.to_bytes(2, "little") + bytes([pic.rec]))
        if p.prefix:
            font(p.font, 0)
            out.extend(p.prefix.encode() + b"\t")
        for text, style in p.runs:
            font(*run_font(p, style))
            out.extend(text.encode("ascii"))
        if not p.runs and not p.prefix and not p.pic:
            font(p.font, 0)
        out.append(CR)
    out.append(0 if last else PAGE_BREAK)
    return bytes(out)


def cvt(name, records, note=b"", pictures=()):
    """the document as a convert file: records the pages', pictures the pictures' (from record 64)"""
    if len(records) > PAGES:
        raise SystemExit(f"{len(records)} pages: geoWrite takes {PAGES} at most")
    records = list(records) + [b""] * (PICTURES[0] - len(records)) + list(pictures)
    data = bytearray()
    table = bytearray(254)
    for r in range(127):
        body = records[r] if r < len(records) else b""
        if not body:
            table[2 * r:2 * r + 2] = bytes([0, 0xFF])
            continue
        blocks = (len(body) + 253) // 254
        last = len(body) - (blocks - 1) * 254
        table[2 * r:2 * r + 2] = bytes([blocks, last + 1])
        data += body + bytes(blocks * 254 - len(body))
    t = time.localtime()
    e = bytearray(254)
    e[0] = 0x83
    e[3:19] = name.encode("ascii")[:16].ljust(16, b"\xa0")
    e[21], e[22] = VLIR, APP_DATA
    e[23:28] = bytes([t.tm_year % 100, t.tm_mon, t.tm_mday, t.tm_hour, t.tm_min])
    e[28:30] = (2 + len(data) // 254).to_bytes(2, "little")
    e[30:58] = b"PRG formatted GEOS file V1.0"
    h = bytearray(254)                          # the header block, without its link (offsets 2 less than GEOS's)
    h[0:3] = bytes([3, 21, 0x80 | 63])
    h[3:66] = ICON
    h[66], h[67], h[68] = 0x83, APP_DATA, VLIR
    h[0x4b:0x4b + len(CLASS)] = CLASS
    h[0x73:0x73 + len(PARENT)] = PARENT
    h[0x87:0x90] = bytes([1, 0, 0, 0, 0, 0, 0]) + PAGE.to_bytes(2, "little")   # first page 1, no header/footer
    h[0x9e:0x9e + min(len(note), 95)] = note[:95]
    return bytes(e) + bytes(h) + bytes(table) + bytes(data)


def convert(md, name, note=b"", fonts=None, base=None, narrow=False):
    """(the .cvt, its pages); base: the folder of the Markdown's images (None: their alt text); narrow: see
    NARROW"""
    fonts = fonts or Fonts()
    paras = parse(md, fonts, base, narrow)
    pics = [pic for p in paras if p.pic for pic in p.pic]
    for k, pic in enumerate(pics):
        pic.rec = PICTURES[k]
    pages = paginate(fonts, paras)
    records = [page_bytes(pg, n + 1 == len(pages)) for n, pg in enumerate(pages)]
    return cvt(name, records, note, [pic.record for pic in pics]), len(pages)


def main(argv=None):
    ap = argparse.ArgumentParser(
        description=__doc__.split("\n\n", 2)[2], formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog="examples:\n"
               "  tools/md2geowrite.py docs/dev/hardware-checklist.md -o ~/mygeos/checklist.cvt --name \"HW Checklist\"\n"
               "      (in a geos-tnfsd folder: on drive B at once, open it in geoWrite and print it)")
    ap.add_argument("md", help="the Markdown file")
    ap.add_argument("-o", "--out", help="the .cvt to write (default: the Markdown's name, .cvt)")
    ap.add_argument("--name", help="its GEOS name, 16 characters at most (default: the Markdown's name)")
    ap.add_argument("--narrow", action="store_true",
                    help="pictures 3\" wide at most, at the left margin: for the Atari geoWrite before its picture "
                         "printing fix, which prints only that part of a line's pictures right")
    a = ap.parse_args(argv)
    stem = os.path.splitext(os.path.basename(a.md))[0]
    name = ascii_text(a.name or stem)[:16]
    out = a.out or os.path.splitext(a.md)[0] + ".cvt"
    md = open(a.md, encoding="utf-8").read()
    data, n = convert(md, name, ascii_text("Made from " + os.path.basename(a.md) + " by md2geowrite.").encode(),
                      base=os.path.dirname(os.path.abspath(a.md)), narrow=a.narrow)
    with open(out, "wb") as f:
        f.write(data)
    print(f"{out}: \"{name}\", {n} page{'s' if n != 1 else ''}")


if __name__ == "__main__":
    main()
