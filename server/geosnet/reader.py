"""Feeds for the FujiNet Reader (apps/reader): blogs, podcasts and news feeds the user subscribes to.

The Atari keeps its subscriptions (on its GEOS disk): each feed's address, its name and the newest post it has seen.
FujiNet's addresses are short (256 characters, the server's own included), so requests name feeds by an id, 8 hex
digits of the feed's address's hash; the server learns an id's address when it hands the id out (find, defaults).
A server that doesn't know an id (restarted, or another of its machines) answers UNKNOWN for it: the app asks find
with the feed's address again, which teaches it, and repeats its request.

    GET /v1/reader/defaults                         FEED|<id>|<name>|<url>|<lang>  the feeds offered to start with
    GET /v1/reader/find?url=<site or feed>          FEED|... the feeds found there (a feed itself, the page's own
                                                    feed links, or the usual places: /feed/, /rss.xml...), or ERR
    GET /v1/reader/counts?f=<id>.<key>,<id>.<key>   COUNT|<id>|<new>|<flag>|<newest> for each, or UNKNOWN|<id>
          key: the newest post the app has seen (an ITEM's key), empty for none; new: the posts newer than it
          (at most MAX_ITEMS); flag: "" , "+" (key no longer in the feed: at least new), "!" (the feed failed);
          newest: the feed's newest post's key now (what the app keeps when the feed is read)
    GET /v1/reader/items?id=<id>&n=20&from=0[&pics=1][&max=5119][&sum=0]
          FEED|<id>|<name>|<total>|<lang>, ITEM|<key>|<title>|<when>|<summary>|<picture>|<size>  newest first
          (from: the first one, for "More..."; size: the post's text in characters; max: items that don't fit the
          app's room left out; sum=0: the summaries left empty, for an app that doesn't show them: more fit)
    GET /v1/reader/post?id=<id>&key=<key>&page=1[&max=2500][&pics=1][&cols=46]
          POST|<page>|<pages>|<title>|<when>, then the page's paragraphs in order:
          H|<heading>  T|<text>  P|<picture id>  C|<code line>  (a list's items are T lines starting "- ")
          C: a <pre>'s lines with their spaces (in ASCII, a '|' as it is), for a fixed-width font, at most cols (46)
          characters: a longer line is broken, a \\ ending each part but the last; a table that fits in cols as C
          lines, its columns lined up (else a paragraph a row, "Header: value; ..."; a layout table, a picture and its caption,
          as its pictures and text)
          Pages end between paragraphs, each at most max bytes (a paragraph longer than a page at a sentence or word)

A post printed with its pictures is printout.py's (/v1/reader/printout), from the same pages.

Pictures are picture.py's (/v1/picture): named by id in ITEM and P lines. Dates are the region's (datefmt),
with the time for today's posts (UTC: a feed doesn't say the reader's time zone). Text: text.py's, in the feed's
language (lang=, as FEED gave it).

Every fetch for a feed the user named, and for the pictures in it, refuses addresses that aren't on the
public internet (app.py safe_fetch): a feed can't make the server reach its own network.
"""

import datetime
import hashlib
import html
import html.parser
import io
import re
import threading
import urllib.parse
import xml.etree.ElementTree as ET

from . import regional
from .headlines import TINY, _image, _when
from .text import ascii_text, field, plain, record

MAX_ITEMS = 30          # the newest posts kept of a feed (some have 600)
TITLE_MAX = 110
SUMMARY_MAX = 260
NAME_MAX = 40
URL_MAX = 200           # a feed's address, as the app can send it back (find?url=...) in FujiNet's 256
FIND_PATHS = ["/feed/", "/feed", "/rss/", "/rss.xml", "/atom.xml", "/feed.xml", "/index.xml",
              "/feeds/posts/default"]


def feed_id(url):
    return hashlib.sha1(url.encode("utf-8", "replace")).hexdigest()[:8]


def item_key(guid):
    return hashlib.sha1(guid.encode("utf-8", "replace")).hexdigest()[:6]


class Registry:
    """feed ids -> addresses, for the feeds handed out lately (and the defaults, always)"""

    def __init__(self, size=20000):
        self.size, self.urls, self.lock = size, {}, threading.Lock()
        self.fixed = set()

    def add(self, url, fixed=False):
        fid = feed_id(url)
        with self.lock:
            if fid not in self.urls and len(self.urls) >= self.size:
                for k in [k for k in self.urls if k not in self.fixed][:self.size // 4]:
                    del self.urls[k]
            self.urls[fid] = url
            if fixed:
                self.fixed.add(fid)
        return fid

    def url(self, fid):
        with self.lock:
            return self.urls.get(fid)


class NotAFeed(ValueError):
    """what was fetched isn't RSS or Atom"""


def lang_of(tag, default="en"):
    """ "es-419", "en-US", "de" -> the language's two letters (regional's languages, else the default)"""
    t = (tag or "").strip().lower()[:2]
    return t if t in regional.LANGS else default


def _child(el, *names):
    """the first child with one of these names (namespaces ignored), its text and the element"""
    for n in names:
        for c in el:
            if c.tag.split("}")[-1] == n:
                return c
    return None


def _text_of(el):
    """an Atom <content type="xhtml"> holds elements, not text"""
    if el is None:
        return ""
    if len(el) and not (el.text or "").strip():
        return "".join(ET.tostring(c, encoding="unicode") for c in el)
    return el.text or ""


def _audio(el):
    """a podcast episode's audio, from its <enclosure> (RSS) or <link rel="enclosure"> (Atom) and itunes:duration:
    "1:12:05, 66 MB (MP3)", or "" for none"""
    url, size, kind = "", 0, ""
    for c in el:
        name = c.tag.split("}")[-1]
        if name == "enclosure" or (name == "link" and c.get("rel") == "enclosure"):
            kind = (c.get("type") or "").lower()
            url = c.get("url") or c.get("href") or ""
            if kind.startswith("audio/") or re.search(r"(?i)\.(mp3|m4a|ogg|opus|wav)(\?|$)", url):
                try:
                    size = int(c.get("length") or 0)
                except ValueError:
                    size = 0
                break
            url = ""
    if not url:
        return ""
    ext = re.search(r"(?i)\.(mp3|m4a|ogg|opus|wav)(\?|$)", url)
    fmt = {"audio/mpeg": "MP3", "audio/mp3": "MP3", "audio/x-m4a": "M4A", "audio/mp4": "M4A",
           "audio/ogg": "OGG", "audio/opus": "OPUS", "audio/wav": "WAV", "audio/x-wav": "WAV"}.get(
        kind, ext.group(1).upper() if ext else "")
    parts = []
    dur = _child(el, "duration")
    t = (dur.text or "").strip() if dur is not None else ""
    if re.fullmatch(r"\d+(:\d{1,2}){0,2}", t):
        secs = 0
        for n in t.split(":"):
            secs = secs * 60 + int(n)
        if secs:
            h, m, sec = secs // 3600, secs // 60 % 60, secs % 60
            parts.append(f"{h}:{m:02}:{sec:02}" if h else f"{m}:{sec:02}")
    if size >= 100_000:
        mb = size / 1_000_000
        parts.append(f"{mb:.1f} MB" if mb < 10 else f"{mb:.0f} MB")
    return ", ".join(parts) + (f" ({fmt})" if fmt else "") if parts or fmt else "a file"


def parse(data, most=MAX_ITEMS):
    """RSS 2.0, RSS 1.0 or Atom, read as it comes (a 6MB podcast feed isn't held whole):
    {"name", "lang", "items": [{"key", "title", "when", "summary", "body", "picture", "link", "audio"}]}, newest
    first as the feed has them (audio: _audio()'s). Raises NotAFeed for something that isn't a feed."""
    name, lang, items, depth = "", "", [], 0
    root_tag = None
    try:
        for event, el in ET.iterparse(io.BytesIO(data), events=("start", "end")):
            tag = el.tag.split("}")[-1]
            if event == "start":
                if root_tag is None:
                    root_tag = tag
                    if tag not in ("rss", "feed", "RDF"):
                        raise NotAFeed("not a feed")
                    lang = el.get("{http://www.w3.org/XML/1998/namespace}lang", "")     # Atom's
                if tag in ("item", "entry"):
                    depth += 1
                continue
            if tag in ("item", "entry"):
                depth -= 1
                title = _child(el, "title")
                # the whole post: RSS's content:encoded, Atom's content (not Media RSS's media:content, a file)
                body_el = _child(el, "encoded")
                if body_el is None:
                    body_el = _child(el, "content")
                    if body_el is not None and body_el.get("url") is not None:
                        body_el = None
                summary_el = _child(el, "description", "summary")
                body = _text_of(body_el)
                summary = _text_of(summary_el)
                link_el = _child(el, "link")
                link = (link_el.get("href") or link_el.text or "").strip() if link_el is not None else ""
                guid_el = _child(el, "guid", "id")
                guid = (guid_el.text or "").strip() if guid_el is not None else ""
                when_el = _child(el, "pubDate", "published", "updated", "date")
                t = (title.text or "").strip() if title is not None else ""
                if t or summary or body:
                    items.append({"key": item_key(guid or link or t), "title": t,
                                  "when": _when(when_el.text if when_el is not None else ""),
                                  "summary": summary or body, "body": body or summary,
                                  "picture": _image(el), "link": link, "audio": _audio(el)})
                el.clear()
                if len(items) >= most:
                    break
            elif depth == 0 and tag == "title" and not name:
                name = (el.text or "").strip()
            elif depth == 0 and tag == "language" and not lang:
                lang = el.text or ""
    except ET.ParseError as e:
        if not items:
            raise NotAFeed(f"not a feed ({e})")
    if root_tag is None:
        raise NotAFeed("not a feed")
    seen = {}
    for it in items:
        if it["picture"]:
            seen[it["picture"]] = seen.get(it["picture"], 0) + 1
    for it in items:            # a picture on several posts is the site's logo
        if it["picture"] and seen[it["picture"]] >= 3:
            it["picture"] = None
    return {"name": name, "lang": lang_of(lang, ""), "items": items}


# --- a post's HTML as paragraphs ---------------------------------------------------------------------------------

BLOCK = {"p", "div", "br", "li", "ul", "ol", "blockquote", "pre", "tr", "table", "section", "article", "figure",
         "figcaption", "hr", "dd", "dt", "dl", "header", "footer", "h1", "h2", "h3", "h4", "h5", "h6"}
SKIP = {"script", "style", "noscript", "iframe", "svg", "button", "form", "object", "video", "audio", "template"}
HEADING = {"h1", "h2", "h3", "h4", "h5", "h6"}


class _Table:
    """a table's rows of cells as they're read; its pictures (a layout table's: Blogger's picture and caption)"""

    def __init__(self):
        self.rows, self.row, self.cell, self.head, self.pics, self.depth = [], None, None, False, [], 0


class _Paragraphs(html.parser.HTMLParser):
    """[("H"|"T"|"C"|"P"|"G", text, picture URL, or (G) a table's rows: [[cell text]], its first row a header's)].
    C: a <pre>'s text, its lines and spaces as they are."""

    def __init__(self):
        super().__init__(convert_charrefs=True)
        self.out, self.buf, self.kind, self.skip, self.pre = [], [], "T", 0, 0
        self.sup = None         # where a superscript's text starts in buf
        self.table = None

    def flush(self):
        text = "".join(self.buf)
        if self.pre:
            text = text.strip("\n")
            if text.strip():
                self.out.append(("C", text))
        else:
            text = re.sub(r"\s+", " ", text).strip()
            if text and text != "-":
                self.out.append((self.kind, text))
        self.buf, self.kind = [], "T"

    def _picture(self, attrs):
        a = dict(attrs)
        src = html.unescape(a.get("src") or "")
        tag_text = "<img " + " ".join(f'{k}="{v}"' for k, v in attrs if v is not None) + ">"
        if (src.startswith(("http://", "https://")) and "/emoji/" not in src and not TINY.search(tag_text)
                and not src.lower().endswith(".svg")):
            return src
        return None

    def _power(self, buf):
        """a superscript's text (from self.sup in buf) as a power: 2^-1 read as 2-1 without it (Ken Shirriff's 8087
        posts); 2^(n+1)"""
        if self.sup is None:
            return
        t = "".join(buf[self.sup:]).strip()
        del buf[self.sup:]
        if t:
            buf.append("^" + (t if re.fullmatch(r"-?\w+", t) else f"({t})"))
        self.sup = None

    def _table_tag(self, tag, attrs):
        t = self.table
        if tag == "table":
            t.depth += 1            # a table in a table: its cells' text the outer cell's
        elif t.depth == 1 and tag == "tr":
            t.row = []
            t.rows.append(t.row)
        elif t.depth == 1 and tag in ("td", "th"):
            if t.row is None:
                t.row = []
                t.rows.append(t.row)
            t.cell = []
            t.row.append(t.cell)
            if tag == "th" and len(t.rows) == 1:
                t.head = True
        elif tag == "img":
            src = self._picture(attrs)
            if src:
                t.pics.append(src)
        elif tag == "sup" and t.cell is not None:
            self.sup = len(t.cell)
        elif tag in BLOCK and t.cell is not None:
            t.cell.append(" ")

    def _table_end(self, tag):
        t = self.table
        if tag == "table":
            t.depth -= 1
            if t.depth == 0:
                self.table = None
                rows = [[re.sub(r"\s+", " ", "".join(c)).strip() for c in r] for r in t.rows]
                rows = [r for r in rows if any(r)]
                cols = max((len(r) for r in rows), default=0)
                if t.pics or cols < 2:
                    # a layout table (a picture and its caption): its pictures and text as they come
                    for src in t.pics:
                        self.out.append(("P", src))
                    for r in rows:
                        for c in r:
                            if c:
                                self.out.append(("T", c))
                else:
                    self.out.append(("G", (rows, t.head)))
        elif t.depth == 1 and tag in ("td", "th"):
            t.cell = None
        elif tag == "sup" and t.cell is not None:
            self._power(t.cell)

    def handle_starttag(self, tag, attrs):
        if tag in SKIP:
            self.skip += 1
            return
        if self.skip:
            return
        if self.table is not None:
            self._table_tag(tag, attrs)
            return
        if tag == "table":
            self.flush()
            self.table = _Table()
            self.table.depth = 1
            return
        if tag == "br" and self.pre:
            self.buf.append("\n")
            return
        if tag in BLOCK and not (self.pre and tag != "pre"):
            self.flush()
        if tag in HEADING:
            self.kind = "H"
        elif tag == "li":
            self.buf.append("- ")
        elif tag == "pre":
            self.pre += 1
        elif tag == "sup":
            self.sup = len(self.buf)
        elif tag == "img":
            src = self._picture(attrs)
            if src:
                self.flush()
                self.out.append(("P", src))

    def handle_endtag(self, tag):
        if tag in SKIP:
            self.skip = max(0, self.skip - 1)
            return
        if self.skip:
            return
        if self.table is not None:
            self._table_end(tag)
            return
        if tag == "pre":
            self.flush()
            self.pre = max(0, self.pre - 1)
            return
        if tag == "sup":
            self._power(self.buf)
        if tag in BLOCK and not self.pre:
            self.flush()

    def handle_data(self, data):
        if self.skip:
            return
        if self.table is not None:
            if self.table.cell is not None:
                self.table.cell.append(data)
            return
        self.buf.append(data)


def paragraphs(body):
    p = _Paragraphs()
    p.feed(body or "")
    p.close()
    p.flush()
    # one picture once (a post's picture is often both its "featured" image and in its text)
    out, pics = [], set()
    for kind, text in p.out:
        if kind == "P":
            if text in pics:
                continue
            pics.add(text)
        out.append((kind, text))
    return out


def _split(text, most):
    """a paragraph longer than most: at sentences, else at words"""
    parts = []
    while len(text) > most:
        cut = max(text.rfind(". ", 0, most), text.rfind("? ", 0, most), text.rfind("! ", 0, most))
        if cut < most // 3:
            cut = text.rfind(" ", 0, most)
        if cut < most // 3:
            cut = most - 1
        parts.append(text[:cut + 1].strip())
        text = text[cut + 1:].strip()
    if text:
        parts.append(text)
    return parts


PIC_LINE = 13           # "P|" and a picture's id (picture.py's 10 hex digits), and its line's end


def code_text(s, lang, cs):
    """a code line in GEOS's letters, its spaces kept (ascii_text squeezes them); cs None: as it is (printout.py's)"""
    if cs is None:
        return s
    return "".join(part if part.isspace() else ascii_text(part, lang, cs) or "?"
                   for part in re.split(r"( +)", s) if part)


def code_lines(text, cols, lang="en", cs="ascii"):
    """a <pre>'s text as lines of at most cols characters: tabs to 8, a longer line broken with a \\ at the end of
    each part but its last: after its last space that leaves the part at least half full (else at cols - 1),
    the rest from the next word on"""
    out = []
    for line in text.split("\n"):
        line = code_text(line.expandtabs(8).rstrip(), lang, cs)
        while len(line) > cols:
            cut = line.rfind(" ", cols // 2, cols - 1)
            if cut < 0 or not line[:cut].strip():
                cut = cols - 1
            out.append(line[:cut].rstrip() + "\\")
            line = line[cut:].lstrip() if line[cut:cut + 1] == " " else line[cut:]
        out.append(line)
    while out and not out[-1].strip():
        out.pop()
    return out


def table_lines(rows, head, cols, lang="en", cs="ascii"):
    """a table: ("C", line)s, its columns lined up (a rule under a header row) when it fits in cols; else a
    ("T", paragraph) a row: "Header: value; Header: value" (or its cells with " / ")"""
    n = max(len(r) for r in rows)
    rows = [r + [""] * (n - len(r)) for r in rows]
    conv = (lambda t, c: t) if cs is None else (lambda t, c: ascii_text(t, lang, c))     # (None: printout.py's)
    grid = [[conv(c, "ascii") for c in r] for r in rows]    # (the app's fixed font: ASCII)
    rows = [[conv(c, cs).replace("|", "/") for c in r] for r in rows]
    widths = [max(len(r[k]) for r in grid) for k in range(n)]
    if sum(widths) + 2 * (n - 1) <= cols:
        out = []
        for i, r in enumerate(grid):
            out.append(("C", "  ".join(c.ljust(widths[k]) for k, c in enumerate(r)).rstrip()))
            if i == 0 and head:
                out.append(("C", "  ".join("-" * w for w in widths)))
        return out
    if head and len(rows) > 1:
        names = rows[0]
        return [("T", "; ".join(f"{names[k]}: {c}" if names[k] else c for k, c in enumerate(r) if c))
                for r in rows[1:]]
    return [("T", " / ".join(c for c in r if c)) for r in rows]


def pages(lines, most):
    """lines (record lines, or ("P", url): a picture's, named only when its page is sent) into pages of at most
    `most` bytes, ending between lines"""
    out, page, size = [], [], 0
    for line in lines:
        n = PIC_LINE if isinstance(line, tuple) else len(line) + 1
        if page and size + n > most:
            out.append(page)
            page, size = [], 0
        page.append(line)
        size += n
    if page:
        out.append(page)
    return out or [[]]


# --- the requests ------------------------------------------------------------------------------------------------

def _when_text(when, s, now):
    """today's time (UTC), this year's date, or an older one's with its year"""
    if not when:
        return ""
    if when.tzinfo is None:
        when = when.replace(tzinfo=datetime.timezone.utc)
    when = when.astimezone(datetime.timezone.utc)
    if when.date() == now.date():
        return regional.time(when, s)
    d = regional.date(when.date(), s, weekday=False)
    if when.year == now.year:
        return d
    yy = f"{when.year % 100:02}"
    if s["datefmt"] == "dmy.":
        return d + yy           # 22.4.16
    if s["datefmt"] in ("mdy", "dmy"):
        return f"{d}/{yy}"      # 4/22/16
    return f"{when.year}-{d}"   # 2016-04-22


def when_text(it, s, now=None):
    """a post's date as the app shows it (printout.py's)"""
    return _when_text(it["when"], s, now or datetime.datetime.now(datetime.timezone.utc))


def feed_name(fetch_feed, registry, fid):
    """a feed's own name, in Unicode (printout.py's)"""
    return html.unescape(fetch_feed(registry.url(fid)).get("name") or "")


def _name(feed, fallback):
    return field(ascii_text(html.unescape(feed.get("name") or fallback), "en"), NAME_MAX)


def defaults_response(defaults, registry):
    lines = []
    for d in defaults:
        fid = registry.add(d["url"], fixed=True)
        lines.append(record("FEED", fid, field(ascii_text(d["name"]), NAME_MAX), d["url"], d.get("lang", "en")))
    return "\n".join(lines) + "\n"


class _Links(html.parser.HTMLParser):
    """a web page's feed links (<link rel="alternate" type="application/rss+xml" href=...>) and its language"""

    def __init__(self):
        super().__init__()
        self.feeds, self.lang = [], ""

    def handle_starttag(self, tag, attrs):
        a = {k: v or "" for k, v in attrs}
        if tag == "html" and not self.lang:
            self.lang = a.get("lang", "")
        elif tag == "link" and "alternate" in a.get("rel", "").lower().split() and \
                a.get("type", "").lower() in ("application/rss+xml", "application/atom+xml") and a.get("href"):
            self.feeds.append((a["href"], a.get("title", "")))


def _normal(url):
    """a site's or feed's address as typed: https:// when it has no scheme, / when it has no path"""
    url = url.strip()
    if not re.match(r"(?i)^[a-z][a-z0-9+.-]*://", url):
        url = "https://" + url
    parts = urllib.parse.urlsplit(url)
    if parts.scheme.lower() not in ("http", "https") or not parts.hostname or " " in url:
        raise ValueError("bad address")
    return url if parts.path else url + "/"


def find_response(fetch_feed, raw_fetch, registry, url):
    """fetch_feed(url) -> parse()d feed (cached); raw_fetch(url) -> bytes. The feeds at a site or feed address."""
    try:
        url = _normal(url)
    except ValueError:
        return record("ERR", "That isn't a web address") + "\n"
    found = []          # (url, feed)

    def same(a, b):
        """one feed in two forms (Blogger's Atom and RSS): the same name and newest post"""
        first = lambda f: f["items"][0]["title"] if f["items"] else ""
        return a["name"] == b["name"] and first(a) == first(b)

    def try_feed(u):
        if len(u) > URL_MAX or any(f[0] == u for f in found):
            return
        try:
            feed = fetch_feed(u)
        except Exception:
            return
        if not any(same(feed, f[1]) for f in found):
            found.append((u, feed))

    try:
        page = raw_fetch(url)
    except Exception:
        return record("ERR", "Can't reach that address") + "\n"
    page_lang = ""
    try:
        feed = parse(page)
        if len(url) > URL_MAX:
            return record("ERR", "That feed's address is too long") + "\n"
        found.append((url, feed))
    except NotAFeed:
        links = _Links()
        try:
            links.feed(page[:500_000].decode("utf-8", "replace"))
        except Exception:
            pass
        page_lang = links.lang
        for href, title in links.feeds:
            u = urllib.parse.urljoin(url, html.unescape(href))
            if "comments" in u.lower() or "comments" in title.lower():
                continue
            try_feed(u)
            if len(found) >= 3:
                break
        if not found:
            base = "{0.scheme}://{0.netloc}".format(urllib.parse.urlsplit(url))
            for path in FIND_PATHS:
                try_feed(base + path)
                if found:
                    break
    if not found:
        return record("ERR", "No feed found there") + "\n"
    lines = []
    for u, feed in found:
        fid = registry.add(u)
        lang = feed["lang"] or lang_of(page_lang)
        lines.append(record("FEED", fid, _name(feed, urllib.parse.urlsplit(u).hostname), u, lang))
    return "\n".join(lines) + "\n"


def counts_response(fetch_feed, registry, spec, parallel=map):
    """spec: "id.key,id.key"; parallel(fn, list): map, or a thread pool's (feeds fetched at once)"""
    asks = []
    for part in spec.split(",")[:16]:
        fid, _, key = part.partition(".")
        if re.fullmatch(r"[0-9a-f]{8}", fid) and re.fullmatch(r"[0-9a-f]{0,6}", key):
            asks.append((fid, key))

    def one(ask):
        fid, key = ask
        url = registry.url(fid)
        if not url:
            return record("UNKNOWN", fid)
        try:
            keys = [i["key"] for i in fetch_feed(url)["items"]]
        except Exception:
            return record("COUNT", fid, 0, "!", "")
        newest = keys[0] if keys else ""
        if not key:
            return record("COUNT", fid, len(keys), "", newest)
        if key in keys:
            return record("COUNT", fid, keys.index(key), "", newest)
        return record("COUNT", fid, len(keys), "+", newest)

    return "\n".join(parallel(one, asks)) + "\n" if asks else record("ERR", "No feeds asked for") + "\n"


def items_response(fetch_feed, registry, fid, s, n=20, start=0, picture=None, most=None, now=None, summaries=True):
    url = registry.url(fid)
    if not url:
        return record("UNKNOWN", fid) + "\n"
    feed = fetch_feed(url)
    now = now or datetime.datetime.now(datetime.timezone.utc)
    lang, cs = s["lang"], s["charset"]
    items = feed["items"]
    lines = [record("FEED", fid, _name(feed, urllib.parse.urlsplit(url).hostname), len(items),
                    feed["lang"] or lang)]
    for it in items[start:start + n]:
        fields = ["ITEM", it["key"], field(ascii_text(html.unescape(it["title"]), lang, cs) or "(untitled)",
                                           TITLE_MAX),
                  _when_text(it["when"], s, now),
                  field(plain(it["summary"], lang, cs), SUMMARY_MAX) if summaries else "",
                  picture(it["picture"]) if picture and it["picture"] else "",
                  str(len(plain(it["body"], lang)))]
        line = "|".join(fields)
        if most and len("\n".join(lines + [line])) + 1 > most:
            break
        lines.append(line)
    return "\n".join(lines) + "\n"


def post_item(fetch_feed, registry, fid, key):
    """a post's feed item, or the answer that it can't be had (a str)"""
    url = registry.url(fid)
    if not url:
        return record("UNKNOWN", fid) + "\n"
    it = next((i for i in fetch_feed(url)["items"] if i["key"] == key), None)
    if it is None:
        return record("ERR", "That post is no longer in the feed") + "\n"
    return it


def post_paragraphs(it):
    """a post's paragraphs (paragraphs()), its podcast's audio and its picture first when there are"""
    paras = paragraphs(it["body"])
    if it["picture"] and not any(k == "P" for k, _ in paras):
        paras.insert(0, ("P", it["picture"]))       # the post's own picture, when its text has none
    if it.get("audio"):     # a podcast's episode: its audio, which the post's text doesn't mention
        paras.insert(0, ("T", f"Audio: {it['audio']}"))
    return paras


def post_book(paras, lang, cs, most, pictures, cols):
    """the post's pages for the app: [[line]] (a picture's ("P", url)), and for each line the paragraph it's of"""
    head_room = most - 60 - TITLE_MAX
    lines, of = [], []
    for n, (kind, text) in enumerate(paras):
        if kind == "P":
            add = [("P", text)] if pictures else []
        elif kind == "C":
            add = [f"C|{line}" for line in code_lines(text, cols, lang)]      # (ASCII: the app's fixed font)
        elif kind == "G":
            add = []
            for k, t in table_lines(*text, cols, lang, cs):
                add += [f"C|{t}"] if k == "C" else [f"T|{part}" for part in _split(t, head_room - 4)]
        else:
            t = ascii_text(text, lang, cs).replace("|", "/")
            add = [f"{kind}|{part}" for part in _split(t, head_room - 4) if part]
        lines += add
        of += [n] * len(add)
    if not lines:
        lines, of = [record("T", "(This post has no text in its feed.)")], [None]
    book = pages(lines, head_room)
    owner, k = [], 0
    for pg in book:
        owner.append(of[k:k + len(pg)])
        k += len(pg)
    return book, owner


def post_response(fetch_feed, registry, fid, key, s, page=1, most=2500, picture=None, now=None, cols=46):
    it = post_item(fetch_feed, registry, fid, key)
    if isinstance(it, str):
        return it
    now = now or datetime.datetime.now(datetime.timezone.utc)
    lang, cs = s["lang"], s["charset"]
    book, _ = post_book(post_paragraphs(it), lang, cs, most, picture, cols)
    page = max(1, min(page, len(book)))
    head = record("POST", page, len(book), field(ascii_text(html.unescape(it["title"]), lang, cs), TITLE_MAX),
                  _when_text(it["when"], s, now))
    # the page's pictures named (and fetched meanwhile, picture()), only the page's
    body = [record("P", picture(line[1])) if isinstance(line, tuple) else line for line in book[page - 1]]
    return "\n".join([head] + body) + "\n"
