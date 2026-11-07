"""GEOS-1, the apps' character sets for their languages: codes 32-127 are ASCII (GEOS's), 128-158 a language's
letters with accents and signs, in the order below. A GEOS font has at most 127 characters, 32-158: the kernal's
width lookup (GetChWdth1) doubles code-32 into an 8-bit index and reads the next entry too, so 31 more: one set a
language, and a font each (tools/mkfont.py, the disk's "FujiNet Fonts"). The server sends them when an app asks
for charset=geos1, in the request's language, and spells the rest in ASCII.
"""

SETS = {
    "en": "éèêëáàâäíîïóôöúùûüñçßÉÁÖÜ" + "°€£«»",
    "de": "äöüßÄÖÜéèáàç" + "°€£«»§",
    "fr": "àâçéèêëîïôœùûüÀÂÇÉÈÊËÎÏÔŒÙÛ" + "°€«»",      # not æ, ÿ, Æ, Ÿ, Ü: 31 at most
    "es": "áéíóúñüÁÉÍÓÚÑÜ¿¡" + "°€«»",
    "it": "àèéìíòóùúÀÈÉÌÍÒÓÙÚ" + "°€«»",
    "pl": "ąćęłńóśźżĄĆĘŁŃÓŚŹŻ" + "°€«»",
    "cs": "áčďéěíňóřšťúůýžÁČĎÉĚÍŇÓŘŠŤÚŮÝŽ" + "°",       # not €: Czech prices are in Kc
}
FIRST = 0x80
LAST = 0x9e
CODES = {lang: {c: FIRST + i for i, c in enumerate(chars)} for lang, chars in SETS.items()}

for _lang, _chars in SETS.items():
    assert FIRST + len(_chars) - 1 <= LAST, _lang
    assert len(set(_chars)) == len(_chars), _lang


def codes(lang):
    """A language's {character: code}; English's for one without a set."""
    return CODES.get(lang, CODES["en"])


def decode(text, lang):
    """GEOS-1 text from an app (its bytes as Latin-1 characters, as a query decoded as Latin-1 has them) to
    Unicode: a place name it sends back, say."""
    chars = SETS.get(lang, SETS["en"])
    return "".join(chars[ord(c) - FIRST] if FIRST <= ord(c) < FIRST + len(chars) else c for c in text)
