"""Headlines from RSS/Atom feeds (and Hacker News's API) for the GEOS News app.

Only what feeds publish for this: headline, short summary, source and time; no article text.

    NEWS|1
    SRC|<id>|<name>                         the region's sources (for the app's source menu)
    FEED|<id>|<name>|<updated>              the one shown
    ITEM|<headline>|<when>|<summary>
    ...
    ERR|<message>
"""

import datetime
import email.utils
import json
import xml.etree.ElementTree as ET

from . import regional
from .text import ascii_text, field, plain, record

HN_TOP = "https://hacker-news.firebaseio.com/v0/topstories.json"
HN_ITEM = "https://hacker-news.firebaseio.com/v0/item/{}.json"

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


def parse_feed(data):
    """RSS 2.0, RSS 1.0 (RDF) or Atom: [(title, datetime or None, summary html)]"""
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
            items.append((title, when, summary))
    return items


def hacker_news(fetch, n):
    ids = json.loads(fetch(HN_TOP))[:n]
    items = []
    for i in ids:
        it = json.loads(fetch(HN_ITEM.format(i)))
        if not it or it.get("type") != "story":
            continue
        when = datetime.datetime.fromtimestamp(it.get("time", 0), datetime.timezone.utc)
        summary = f"{it.get('score', 0)} points, {it.get('descendants', 0)} comments"
        if it.get("url"):
            host = it["url"].split("/")[2] if "//" in it["url"] else it["url"]
            summary += f" - {host}"
        items.append((it.get("title", ""), when, summary))
    return items


def news_response(fetch, feeds, source_id, s, n=15, now=None):
    lang = s["lang"]
    sources = sources_for(feeds, s["region"], lang)
    lines = [record("NEWS", 1)]
    for f in sources:
        lines.append(record("SRC", f["id"], f["name"]))
    src = next((f for f in sources if f["id"] == source_id), sources[0] if sources else None)
    if src is None:
        lines.append(record("ERR", "No news sources for this region"))
        return "\n".join(lines) + "\n"
    if src.get("type") == "hn":
        items = hacker_news(fetch, n)
    else:
        items = parse_feed(fetch(src["url"]))[:n]
    now = now or datetime.datetime.now(datetime.timezone.utc)
    tz = datetime.timezone(datetime.timedelta(hours=src.get("utc_offset", 0)))
    lines.append(record("FEED", src["id"], src["name"], regional.stamp(now.astimezone(tz), s)))
    for title, when, summary in items:
        w = ""
        if when:
            if when.tzinfo is None:
                when = when.replace(tzinfo=datetime.timezone.utc)
            local = when.astimezone(tz)
            w = regional.time(local, s) if local.date() == now.astimezone(tz).date() \
                else regional.date(local.date(), s)
        lines.append("|".join(["ITEM", field(ascii_text(title, lang), TITLE_MAX), w,
                               field(plain(summary, lang), SUMMARY_MAX)]))
    return "\n".join(lines) + "\n"
