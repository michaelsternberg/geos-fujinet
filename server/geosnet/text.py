"""Text for GEOS's system font: 7-bit ASCII, transliterated per language, one record per line."""

import html
import re
import unicodedata

# letters that read better spelled out than stripped of their accents, per language
_BY_LANG = {
    "de": {"ä": "ae", "ö": "oe", "ü": "ue", "Ä": "Ae", "Ö": "Oe", "Ü": "Ue", "ß": "ss"},
    "sv": {"å": "aa", "Å": "Aa", "ä": "ae", "ö": "oe", "Ä": "Ae", "Ö": "Oe"},
    "da": {"å": "aa", "Å": "Aa", "æ": "ae", "Æ": "Ae", "ø": "oe", "Ø": "Oe"},
    "no": {"å": "aa", "Å": "Aa", "æ": "ae", "Æ": "Ae", "ø": "oe", "Ø": "Oe"},
}
_COMMON = {
    "ß": "ss", "æ": "ae", "Æ": "AE", "œ": "oe", "Œ": "OE", "ø": "o", "Ø": "O", "ł": "l", "Ł": "L", "đ": "d",
    "Đ": "D", "þ": "th", "Þ": "Th", "ð": "d", "ı": "i",
    "‘": "'", "’": "'", "‚": "'", "‛": "'", "′": "'",
    "“": '"', "”": '"', "„": '"', "‟": '"', "«": '"', "»": '"', "″": '"',
    "–": "-", "—": "-", "―": "-", "−": "-", "‐": "-", "‑": "-",
    "…": "...", " ": " ", " ": " ", " ": " ", " ": " ", " ": " ",
    "€": "EUR", "£": "GBP", "¥": "JPY", "°": " deg", "·": "-", "•": "-",
    "×": "x", "½": "1/2", "¼": "1/4", "¾": "3/4", "™": "(TM)", "©": "(C)",
    "®": "(R)", "²": "2", "³": "3", "¹": "1",
}


def ascii_text(s, lang="en"):
    """Unicode to printable 7-bit ASCII (32-126) for GEOS, keeping words readable."""
    if not s:
        return ""
    table = dict(_COMMON)
    table.update(_BY_LANG.get(lang, {}))
    out = []
    for ch in s:
        if ch in table:
            out.append(table[ch])
            continue
        if 32 <= ord(ch) < 127:
            out.append(ch)
            continue
        if ch in "\t\r\n":
            out.append(" ")
            continue
        base = unicodedata.normalize("NFKD", ch)
        base = "".join(c for c in base if 32 <= ord(c) < 127)
        out.append(base)
    return re.sub(r"\s+", " ", "".join(out)).strip()


_TAG = re.compile(r"<[^>]+>")


def plain(s, lang="en"):
    """HTML (as in feed summaries) to plain ASCII text."""
    if not s:
        return ""
    s = re.sub(r"(?i)<br\s*/?>|</p>", " ", s)
    s = _TAG.sub("", s)
    s = html.unescape(s)
    return ascii_text(s, lang)


def field(s, limit=None):
    """A field of a record line: no separators or line ends, cut to limit characters at a word."""
    s = s.replace("|", "/").replace("\n", " ").replace("\r", " ")
    if limit and len(s) > limit:
        cut = s[:limit - 3]
        sp = cut.rfind(" ")
        if sp > limit // 2:
            cut = cut[:sp]
        s = cut.rstrip(" ,.;:-") + "..."
    return s


def record(kind, *fields):
    return "|".join([kind] + [field(str(f)) for f in fields])
