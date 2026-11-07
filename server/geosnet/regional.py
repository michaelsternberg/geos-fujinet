"""Regional settings: units, dates and times as the apps' "FujiNet Prefs" ask for them."""

import datetime

from .text import ascii_text

# region presets: what the apps start with (every setting can be changed on its own)
PRESETS = {
    "us": {"temp": "f", "wind": "mph", "precip": "in", "datefmt": "mdy", "clock": 12, "lang": "en"},
    "ca": {"temp": "c", "wind": "kmh", "precip": "mm", "datefmt": "ymd", "clock": 12, "lang": "en"},
    "uk": {"temp": "c", "wind": "mph", "precip": "mm", "datefmt": "dmy", "clock": 24, "lang": "en"},
    "eu": {"temp": "c", "wind": "kmh", "precip": "mm", "datefmt": "dmy.", "clock": 24, "lang": "en"},
}

TEMPS = ("c", "f")
WINDS = ("kmh", "mph", "ms")
PRECIPS = ("mm", "in")
DATEFMTS = ("mdy", "dmy", "dmy.", "ymd")
LANGS = ("en", "de", "fr", "es", "it", "pl", "cs")
CHARSETS = ("ascii", "geos1")     # geos1: the apps' font (charset.py), when they ask for it

_DAYS = {
    "en": ["Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"],
    "de": ["Mo", "Di", "Mi", "Do", "Fr", "Sa", "So"],
    "fr": ["lun", "mar", "mer", "jeu", "ven", "sam", "dim"],
    "es": ["lun", "mar", "mié", "jue", "vie", "sáb", "dom"],
    "it": ["lun", "mar", "mer", "gio", "ven", "sab", "dom"],
    "pl": ["pon", "wt", "śr", "czw", "pt", "sob", "ndz"],
    "cs": ["po", "út", "st", "čt", "pá", "so", "ne"],
}


def settings(query):
    """Settings from a request's query (dict of lists), the region's preset filling the gaps."""
    def one(name):
        v = query.get(name)
        return v[0].lower() if v else None

    region = one("region")
    s = dict(PRESETS.get(region, PRESETS["us"]))
    s["region"] = region if region in PRESETS else "us"
    s["charset"] = "ascii"
    for name, allowed in (("temp", TEMPS), ("wind", WINDS), ("precip", PRECIPS), ("datefmt", DATEFMTS),
                          ("lang", LANGS), ("charset", CHARSETS)):
        v = one(name)
        if v in allowed:
            s[name] = v
    clock = one("clock")
    if clock in ("12", "24"):
        s["clock"] = int(clock)
    return s


def temp(c, s):
    if c is None:
        return "?"
    if s["temp"] == "f":
        return f"{round(c * 9 / 5 + 32)}F"
    return f"{round(c)}C"


def wind(kmh, s):
    if kmh is None:
        return "?"
    if s["wind"] == "mph":
        return f"{round(kmh / 1.609344)} mph"
    if s["wind"] == "ms":
        return f"{round(kmh / 3.6)} m/s"
    return f"{round(kmh)} km/h"


def precip(mm, s):
    if mm is None:
        return "?"
    if s["precip"] == "in":
        return f"{mm / 25.4:.2f} in"
    return f"{mm:.1f} mm" if mm < 10 else f"{round(mm)} mm"


def date(d, s, weekday=True):
    """A date (datetime.date) as the region writes it, with the weekday's short name."""
    if s["datefmt"] == "mdy":
        t = f"{d.month}/{d.day}"
    elif s["datefmt"] == "dmy":
        t = f"{d.day}/{d.month}"
    elif s["datefmt"] == "dmy.":
        t = f"{d.day}.{d.month}."
    else:
        t = f"{d.month:02}-{d.day:02}"
    if weekday:
        day = _DAYS.get(s["lang"], _DAYS["en"])[d.weekday()]
        t = f"{ascii_text(day, s['lang'], s.get('charset', 'ascii'))} {t}"
    return t


def time(t, s):
    """A time (datetime.time or datetime) as the region writes it."""
    if s["clock"] == 12:
        h = t.hour % 12 or 12
        return f"{h}:{t.minute:02} {'AM' if t.hour < 12 else 'PM'}"
    return f"{t.hour}:{t.minute:02}"


def stamp(dt, s):
    """Date and time, for "updated ..." lines."""
    return f"{date(dt.date(), s, weekday=False)} {time(dt, s)}"


def parse_iso(s):
    return datetime.datetime.fromisoformat(s.replace("Z", "+00:00"))
