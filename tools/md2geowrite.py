#!/usr/bin/python3
"""md2geowrite: a Markdown file as a geoWrite document (a .cvt), text only.

    tools/md2geowrite.py FILE.md [-o OUT.cvt] [--name "GEOS NAME"]

A Markdown file made into a geoWrite 2.1 document, a convert file (.cvt) for GEOS: for geos-tnfsd's folder (drive
B), the GEOS Store, or CVT Install.

Headings (University, bold), paragraphs (Roma 12), **bold**, *italic*, lists (-, *, +, 1.) and task lists
(- [ ], - [x]) with a hanging indent, > quotes (indented, italic), code blocks and `code` in Commodore 10,
monospaced (`code` in a heading: in the heading's font); links as their text. Letters outside ASCII are spelled
in ASCII. Images are left out (their alt text in brackets).

The document is geoWrite 2.1's ("Write Image V2.0"): a VLIR file, a record a page (0-60), each page's text with
its escapes: $11 a ruler (margins, tabs, paragraph indent, alignment), $17 a font (ID and size, style), $0D a
paragraph's end, $0C a page's end and $00 the document's. The tool lays out the lines with the fonts' own widths
(geos-atari's ramdisk/cvt-320k fonts and platforms/atari/cvt/COMMODOR.CVT, the ones on GEOS_FUJINET.ATR) to put
the page breaks where geoWrite would. A code block's line longer than 57 characters wraps.
"""

import argparse
import os
import re
import sys
import time
import unicodedata

HERE = os.path.dirname(os.path.abspath(__file__))
GEOS_ATARI = os.path.abspath(os.environ.get("GEOS_ATARI", os.path.join(HERE, "..", "..", "geos-atari")))
sys.path.insert(0, os.path.join(GEOS_ATARI, "tools"))
import geosimg  # noqa: E402

FONT_DIR = os.path.join(GEOS_ATARI, "ramdisk", "cvt-320k")
COMMODORE_CVT = os.path.join(HERE, "..", "platforms", "atari", "cvt", "COMMODOR.CVT")
FONT_FILES = {1: "UNIVERSI.CVT", 2: "CALIFORN.CVT", 3: "ROMA.CVT", 26: COMMODORE_CVT}
UNIVERSITY, CALIFORNIA, ROMA, COMMODORE = 1, 2, 3, 26

BOLD, ITALIC, UNDERLINE = 0x40, 0x10, 0x80
INLINE_CODE = 0x100         # a run's style bit (not geoWrite's): `code`, in CODE's font
ESC_RULER, NEWCARDSET, CR, PAGE_BREAK = 0x11, 0x17, 0x0D, 0x0C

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


# --- fonts ---

class Fonts:
    """The GEOS fonts' widths: width(text, (id, size), style)."""

    def __init__(self, folder=FONT_DIR):
        self.widths = {}
        for fid, fn in FONT_FILES.items():
            _, _, kind, data = geosimg.parse_cvt(open(os.path.join(folder, fn), "rb").read())
            for size, (count, _, b) in enumerate(data[0]):
                if count:
                    io = b[4] | b[5] << 8
                    idx = [b[io + 2 * j] | b[io + 2 * j + 1] << 8 for j in range(97)]
                    self.widths[(fid, size)] = [idx[j + 1] - idx[j] for j in range(96)]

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

    def __init__(self, font, rs, left=0, first=None, prefix="", align=LEFT, space=False, keep=False):
        self.font, self.runs, self.left = font, rs, left
        self.first = left if first is None else first
        self.prefix, self.align, self.space, self.keep = prefix, align, space, keep


LIST = re.compile(r"^(\s*)([-*+]|\d+[.)])\s+(\[[ xX]\]\s+)?(.*)$")


def parse(md):
    paras, lines, i = [], md.replace("\r\n", "\n").split("\n"), 0
    gap = False                                 # an empty line before the next block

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
        while i < len(lines) and lines[i].strip() and not LIST.match(lines[i]) \
                and not re.match(r"^(#{1,6}\s|```|~~~|>)", lines[i].strip()):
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
        r = ruler(p.left, p.first, tabs=[p.left] if p.prefix else [], align=p.align)
        if r != cur_ruler:
            out.extend(r)
            cur_ruler = r
        if p.prefix:
            font(p.font, 0)
            out.extend(p.prefix.encode() + b"\t")
        for text, style in p.runs:
            font(*run_font(p, style))
            out.extend(text.encode("ascii"))
        if not p.runs and not p.prefix:
            font(p.font, 0)
        out.append(CR)
    out.append(0 if last else PAGE_BREAK)
    return bytes(out)


def cvt(name, records, note=b""):
    if len(records) > PAGES:
        raise SystemExit(f"{len(records)} pages: geoWrite takes {PAGES} at most")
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


def convert(md, name, note=b"", fonts=None):
    fonts = fonts or Fonts()
    pages = paginate(fonts, parse(md))
    records = [page_bytes(pg, n + 1 == len(pages)) for n, pg in enumerate(pages)]
    return cvt(name, records, note), len(pages)


def main(argv=None):
    ap = argparse.ArgumentParser(
        description=__doc__.split("\n\n", 2)[2], formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog="examples:\n"
               "  tools/md2geowrite.py docs/hardware-checklist.md -o ~/mygeos/checklist.cvt --name \"HW Checklist\"\n"
               "      (in a geos-tnfsd folder: on drive B at once, open it in geoWrite and print it)\n\n"
               "GEOS_ATARI=dir: geos-atari (default next to this checkout), for its fonts and tools/geosimg.py.")
    ap.add_argument("md", help="the Markdown file")
    ap.add_argument("-o", "--out", help="the .cvt to write (default: the Markdown's name, .cvt)")
    ap.add_argument("--name", help="its GEOS name, 16 characters at most (default: the Markdown's name)")
    a = ap.parse_args(argv)
    stem = os.path.splitext(os.path.basename(a.md))[0]
    name = ascii_text(a.name or stem)[:16]
    out = a.out or os.path.splitext(a.md)[0] + ".cvt"
    md = open(a.md, encoding="utf-8").read()
    data, n = convert(md, name, ascii_text("Made from " + os.path.basename(a.md) + " by md2geowrite.").encode())
    with open(out, "wb") as f:
        f.write(data)
    print(f"{out}: \"{name}\", {n} page{'s' if n != 1 else ''}")


if __name__ == "__main__":
    main()
