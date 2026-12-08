"""Headlines from RSS/Atom feeds for the GEOS Headlines app.

Only what feeds publish for this: headline, short summary, source and time; no article text.

    HEADLINES|1
    SRC|<id>|<name>                         the region's sources (for the app's source menu)
    FEED|<id>|<name>|<updated>              the one shown
    ITEM|<headline>|<when>|<summary>[|<picture>]
    ...

<picture>: with pics=1 in the request (the apps that show pictures ask for it; older ones would show the field as
text), the id of the item's picture for /v1/picture (picture.py), empty when it has none.
    ERR|<message>
"""

import datetime
import email.utils
import html
import re
import xml.etree.ElementTree as ET

from . import regional
from .text import ascii_text, field, plain, record

TITLE_MAX = 110
SUMMARY_MAX = 260


def sources_for(feeds, region, lang):
    """The sources offered in a region and language: [(id, name, url)], the region's own first."""
    out = []
    for f in feeds:
        regions = f.get("regions", [])
        if (region in regions or "all" in regions) and f.get("lang", "en") == lang:
            out.append(f)
    if not out and lang != "en":
        return sources_for(feeds, region, "en")
    out.sort(key=lambda f: ("all" in f.get("regions", []), f.get("order", 50)))
    return out


def _text(el, *names):
    for n in names:
        found = el.find(n)
        if found is not None and (found.text or "").strip():
            return found.text
        # namespaced (Atom, RSS 1.0, Dublin Core)
        for child in el:
            if child.tag.split("}")[-1] == n and (child.text or "").strip():
                return child.text
    return ""


def _when(s):
    if not s:
        return None
    s = s.strip()
    try:
        return email.utils.parsedate_to_datetime(s)
    except (TypeError, ValueError):
        pass
    try:
        return datetime.datetime.fromisoformat(s.replace("Z", "+00:00"))
    except ValueError:
        return None


PICTURE_MIN_W = 288     # a feed's sizes of a picture: the smallest at least this wide (less to fetch)
IMG = re.compile(r"""<img\b[^>]*>""", re.I)
SRC = re.compile(r"""\bsrc\s*=\s*["']([^"']+)["']""", re.I)
TINY = re.compile(r"""\b(?:width|height)\s*=\s*["']?[01]["'\s/>]""", re.I)


def _image(el):
    """an item's picture: Media RSS's (the smallest at least PICTURE_MIN_W wide), an image enclosure, or the first
    <img> in its text; None for none (emoji and 1-pixel trackers aren't pictures)"""
    found = []          # (width or 0, url)
    for child in el.iter():
        tag = child.tag.split("}")[-1]
        url = child.get("url") or child.get("href") or ""
        kind = (child.get("type") or "").lower()
        medium = (child.get("medium") or "").lower()
        if tag in ("content", "thumbnail") and url and (medium == "image" or kind.startswith("image/")
                                                        or (not medium and not kind)):
            found.append((int(child.get("width") or 0), url))
        elif tag in ("enclosure", "link") and url and kind.startswith("image/"):
            found.append((int(child.get("width") or 0), url))
    if not found:
        for child in el:
            if child.tag.split("}")[-1] in ("description", "summary", "content", "encoded") and child.text:
                for m in IMG.finditer(child.text):
                    src = SRC.search(m.group(0))
                    url = html.unescape(src.group(1)) if src else ""
                    if not url or "/emoji/" in url or TINY.search(m.group(0)):
                        continue
                    found.append((0, url))
                    break
            if found:
                break
    found = [(w, u) for w, u in found if u.startswith(("http://", "https://")) and not u.lower().endswith(".svg")]
    if not found:
        return None
    wide = sorted(f for f in found if f[0] >= PICTURE_MIN_W)
    return wide[0][1] if wide else max(found)[1]


def parse_feed(data):
    """RSS 2.0, RSS 1.0 (RDF) or Atom: [(title, datetime or None, summary html, picture URL or None)]"""
    root = ET.fromstring(data)
    items = []
    for el in root.iter():
        tag = el.tag.split("}")[-1]
        if tag not in ("item", "entry"):
            continue
        title = _text(el, "title")
        summary = _text(el, "description", "summary", "content")
        when = _when(_text(el, "pubDate", "published", "updated", "date"))
        if title:
            items.append((title, when, summary, _image(el)))
    # a picture on several items is the site's banner or logo, not theirs
    seen = {}
    for item in items:
        if item[3]:
            seen[item[3]] = seen.get(item[3], 0) + 1
    return [i if not i[3] or seen[i[3]] < 3 else i[:3] + (None,) for i in items]


def headlines_response(fetch, feeds, source_id, s, n=15, now=None, picture=None, most=None):
    """picture(url) -> its id, for the apps that show pictures (pics=1); None: no picture field. most: the bytes
    the app has room for (max=): the items that don't fit left out, rather than the app's copy cut off"""
    lang = s["lang"]
    sources = sources_for(feeds, s["region"], lang)
    lines = [record("HEADLINES", 1)]
    for f in sources:
        lines.append(record("SRC", f["id"], f["name"]))
    src = next((f for f in sources if f["id"] == source_id), sources[0] if sources else None)
    if src is None:
        lines.append(record("ERR", "No news sources for this region"))
        return "\n".join(lines) + "\n"
    items = parse_feed(fetch(src["url"]))[:n]
    now = now or datetime.datetime.now(datetime.timezone.utc)
    tz = datetime.timezone(datetime.timedelta(hours=src.get("utc_offset", 0)))
    lines.append(record("FEED", src["id"], src["name"], regional.stamp(now.astimezone(tz), s)))
    for title, when, summary, image in items:
        w = ""
        if when:
            if when.tzinfo is None:
                when = when.replace(tzinfo=datetime.timezone.utc)
            local = when.astimezone(tz)
            w = regional.time(local, s) if local.date() == now.astimezone(tz).date() \
                else regional.date(local.date(), s)
        cs = s["charset"]
        fields = ["ITEM", field(ascii_text(title, lang, cs), TITLE_MAX), w, field(plain(summary, lang, cs), SUMMARY_MAX)]
        if picture:
            fields.append(picture(image) if image else "")
        line = "|".join(fields)
        if most and len("\n".join(lines + [line])) + 1 > most:
            break
        lines.append(line)
    return "\n".join(lines) + "\n"
