"""Tests of the GEOS apps' server: regional formats, transliteration, feeds, weather, scores, packages.

    python3 -m unittest discover -s server/tests
"""

import datetime
import json
import os
import sys
import tempfile
import unittest
import urllib.parse

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from geosnet import app, charset, headlines, packages, regional, scores, text, weather  # noqa: E402

RSS = b"""<?xml version="1.0" encoding="UTF-8"?>
<rss version="2.0"><channel><title>Test</title>
<item><title>M\xc3\xbcnchen: Stra\xc3\x9fenbahn f\xc3\xa4hrt wieder \xe2\x80\x93 \xe2\x80\x9eendlich\xe2\x80\x9c</title>
<description>&lt;p&gt;Die &lt;b&gt;Linie 17&lt;/b&gt; f\xc3\xa4hrt | wieder.&lt;/p&gt;</description>
<pubDate>Thu, 05 Nov 2026 22:30:00 GMT</pubDate></item>
<item><title>Second</title><description>Short.</description><pubDate>Fri, 06 Nov 2026 08:15:00 GMT</pubDate></item>
</channel></rss>"""

ATOM = b"""<?xml version="1.0" encoding="utf-8"?>
<feed xmlns="http://www.w3.org/2005/Atom"><title>A</title>
<entry><title>Atom entry</title><summary>Sum &amp; more</summary><updated>2026-11-06T09:00:00Z</updated></entry>
</feed>"""

RDF = b"""<?xml version="1.0"?>
<rdf:RDF xmlns:rdf="http://www.w3.org/1999/02/22-rdf-syntax-ns#" xmlns="http://purl.org/rss/1.0/"
 xmlns:dc="http://purl.org/dc/elements/1.1/">
<item><title>RDF item</title><description>Desc</description><dc:date>2026-11-06T07:00:00+01:00</dc:date></item>
</rdf:RDF>"""

GEO = {"results": [
    {"name": "Paris", "latitude": 48.85341, "longitude": 2.3488, "country_code": "FR", "admin1": "Île-de-France"},
    {"name": "Paris", "latitude": 33.66094, "longitude": -95.55551, "country_code": "US", "admin1": "Texas"},
]}

FORECAST = {
    "current": {"time": "2026-11-06T14:15", "temperature_2m": 11.4, "apparent_temperature": 9.0,
                "relative_humidity_2m": 81, "weather_code": 61, "wind_speed_10m": 16.1, "is_day": 1,
                "wind_direction_10m": 300, "wind_gusts_10m": 33.8},
    "daily": {"time": ["2026-11-06", "2026-11-07", "2026-11-08", "2026-11-09"],
              "weather_code": [61, 3, 0, 95],
              "temperature_2m_max": [12.0, 10.6, 9.4, 14.0], "temperature_2m_min": [6.0, 4.4, -1.2, 8.0],
              "precipitation_sum": [3.2, 0.0, 0.0, 12.7], "precipitation_probability_max": [80, 10, 0, 90]},
}

FEEDS = [
    {"id": "bbc", "name": "BBC News", "url": "https://x/bbc", "regions": ["uk", "eu"], "lang": "en", "order": 20},
    {"id": "ts", "name": "tagesschau", "url": "https://x/ts", "regions": ["eu"], "lang": "de", "utc_offset": 1},
    {"id": "ars", "name": "Ars Technica", "url": "https://x/ars", "regions": ["all"], "lang": "en", "order": 80},
    {"id": "ct24", "name": "CT24", "url": "https://x/ct24", "regions": ["eu"], "lang": "cs", "utc_offset": 1},
]


def write(path, data):
    with open(path, "wb" if isinstance(data, bytes) else "w") as f:
        f.write(data)


def q(**kw):
    return {k: [str(v)] for k, v in kw.items()}


class TestText(unittest.TestCase):
    def test_german(self):
        self.assertEqual(text.ascii_text("München Straße Ärger", "de"), "Muenchen Strasse Aerger")

    def test_other_languages_drop_accents(self):
        self.assertEqual(text.ascii_text("été à Montréal", "fr"), "ete a Montreal")
        self.assertEqual(text.ascii_text("España, mañana", "es"), "Espana, manana")
        self.assertEqual(text.ascii_text("København", "en"), "Kobenhavn")
        self.assertEqual(text.ascii_text("København", "da"), "Koebenhavn")

    def test_polish_and_czech(self):
        self.assertEqual(text.ascii_text("Zażółć gęślą jaźń „Łódź”", "pl"), "Zazolc gesla jazn \"Lodz\"")
        self.assertEqual(text.ascii_text("„Příliš žluťoučký kůň“ – úpěl ďábelské ódy", "cs"),
                         "\"Prilis zlutoucky kun\" - upel dabelske ody")

    def test_geos1(self):
        def g(ch, lang):
            return chr(charset.codes(lang)[ch])
        self.assertEqual(text.ascii_text("Zażółć gęślą „Łódź”", "pl", "geos1"),
                         "Za" + g("ż", "pl") + g("ó", "pl") + g("ł", "pl") + g("ć", "pl") + " g" + g("ę", "pl")
                         + g("ś", "pl") + "l" + g("ą", "pl") + ' "' + g("Ł", "pl") + g("ó", "pl") + "d"
                         + g("ź", "pl") + '"')
        self.assertEqual(text.ascii_text("Straße 20°", "de", "geos1"), "Stra" + g("ß", "de") + "e 20" + g("°", "de"))
        # one set a language (a font has room for 32 more characters): others in ASCII
        self.assertEqual(text.ascii_text("Kraków, Brno, Plzeň", "pl", "geos1"),
                         "Krak" + g("ó", "pl") + "w, Brno, Plzen")
        # codes Python counts as white space stay
        self.assertEqual(text.ascii_text("ą ą", "pl", "geos1"), g("ą", "pl") + " " + g("ą", "pl"))
        for lang, chars in charset.SETS.items():
            self.assertLessEqual(max(charset.codes(lang).values()), 0x9e, lang)
        self.assertEqual(charset.decode(text.ascii_text("Kraków, Małopolskie", "pl", "geos1"), "pl"),
                         "Kraków, Małopolskie")

    def test_punctuation_and_symbols(self):
        self.assertEqual(text.ascii_text("“Hi” – it’s 5€ … 20°"),
                         "\"Hi\" - it's 5EUR ... 20 deg")

    def test_only_printable_ascii(self):
        s = text.ascii_text("中文 ok \U0001F600 Ж")
        self.assertTrue(all(32 <= ord(c) < 127 for c in s))
        self.assertIn("ok", s)

    def test_field_cut_at_word(self):
        f = text.field("one two three four five six", 16)
        self.assertTrue(f.endswith("..."))
        self.assertLessEqual(len(f), 16)
        self.assertNotIn("|", text.field("a|b"))


class TestRegional(unittest.TestCase):
    def test_presets(self):
        us = regional.settings(q(region="us"))
        self.assertEqual((us["temp"], us["clock"], us["datefmt"]), ("f", 12, "mdy"))
        uk = regional.settings(q(region="uk"))
        self.assertEqual((uk["temp"], uk["wind"], uk["clock"]), ("c", "mph", 24))
        eu = regional.settings(q(region="eu"))
        self.assertEqual((eu["temp"], eu["wind"], eu["datefmt"]), ("c", "kmh", "dmy."))

    def test_overrides(self):
        s = regional.settings(q(region="us", temp="c", clock="24", lang="fr"))
        self.assertEqual((s["temp"], s["clock"], s["lang"]), ("c", 24, "fr"))
        s = regional.settings(q(region="mars", temp="kelvin"))
        self.assertEqual((s["region"], s["temp"]), ("us", "f"))

    def test_units(self):
        us, eu = regional.settings(q(region="us")), regional.settings(q(region="eu"))
        self.assertEqual(regional.temp(20, us), "68F")
        self.assertEqual(regional.temp(-1.2, eu), "-1C")
        self.assertEqual(regional.wind(16.1, us), "10 mph")
        self.assertEqual(regional.wind(16.1, eu), "16 km/h")
        self.assertEqual(regional.wind(18, regional.settings(q(wind="ms"))), "5 m/s")
        self.assertEqual(regional.precip(12.7, us), "0.50 in")
        self.assertEqual(regional.precip(3.2, eu), "3.2 mm")

    def test_dates_and_times(self):
        d = datetime.date(2026, 11, 6)
        t = datetime.time(14, 5)
        self.assertEqual(regional.date(d, regional.settings(q(region="us"))), "Fri 11/6")
        self.assertEqual(regional.date(d, regional.settings(q(region="uk"))), "Fri 6/11")
        self.assertEqual(regional.date(d, regional.settings(q(region="eu", lang="de"))), "Fr 6.11.")
        self.assertEqual(regional.date(d, regional.settings(q(region="eu", lang="pl"))), "pt 6.11.")
        self.assertEqual(regional.date(d, regional.settings(q(region="eu", lang="cs"))), "pa 6.11.")
        self.assertEqual(regional.time(t, regional.settings(q(region="us"))), "2:05 PM")
        self.assertEqual(regional.time(datetime.time(0, 30), regional.settings(q(region="us"))), "12:30 AM")
        self.assertEqual(regional.time(t, regional.settings(q(region="eu"))), "14:05")


class TestHeadlines(unittest.TestCase):
    def test_feed_formats(self):
        self.assertEqual(headlines.parse_feed(RSS)[1][0], "Second")
        self.assertEqual(headlines.parse_feed(ATOM)[0][0], "Atom entry")
        self.assertEqual(headlines.parse_feed(RDF)[0][0], "RDF item")
        self.assertIsNotNone(headlines.parse_feed(RDF)[0][1])

    def test_sources_by_region_and_language(self):
        ids = [f["id"] for f in headlines.sources_for(FEEDS, "uk", "en")]
        self.assertEqual(ids, ["bbc", "ars"])
        self.assertEqual([f["id"] for f in headlines.sources_for(FEEDS, "eu", "de")], ["ts"])
        self.assertEqual([f["id"] for f in headlines.sources_for(FEEDS, "eu", "cs")], ["ct24"])
        # no Italian sources: English ones
        self.assertEqual([f["id"] for f in headlines.sources_for(FEEDS, "us", "it")], ["ars"])

    def test_response(self):
        s = regional.settings(q(region="eu", lang="de"))
        now = datetime.datetime(2026, 11, 6, 10, 0, tzinfo=datetime.timezone.utc)
        body = headlines.headlines_response(lambda url: RSS, FEEDS, "ts", s, now=now)
        lines = body.splitlines()
        self.assertEqual(lines[0], "HEADLINES|1")
        self.assertIn("SRC|ts|tagesschau", lines)
        self.assertTrue(lines[2].startswith("FEED|ts|tagesschau|6.11. 11:00"))
        item = lines[3].split("|")
        self.assertEqual(item[0], "ITEM")
        self.assertEqual(item[1], "Muenchen: Strassenbahn faehrt wieder - \"endlich\"")
        self.assertEqual(item[2], "Do 5.11.")          # yesterday: its date
        self.assertEqual(item[3], "Die Linie 17 faehrt / wieder.")
        self.assertEqual(lines[4].split("|")[2], "9:15")    # today: its time (UTC+1)
        self.assertTrue(all(32 <= ord(c) < 127 for c in body.replace("\n", "")))


class TestWeather(unittest.TestCase):
    def fetch(self, url):
        if url.startswith(weather.GEOCODE_URL):
            name = urllib.parse.parse_qs(urllib.parse.urlsplit(url).query)["name"][0]
            return json.dumps(GEO if name.lower() == "paris" else {})
        return json.dumps(FORECAST)

    def test_ambiguous_place(self):
        body = weather.geo_response(self.fetch, "Paris", regional.settings(q(region="us")))
        places = [ln.split("|") for ln in body.splitlines() if ln.startswith("PLACE|")]
        self.assertEqual([p[3] for p in places], ["Paris, Ile-de-France, FR", "Paris, Texas, US"])
        self.assertEqual(places[0][1:3], ["48.853", "2.349"])

    def test_no_place(self):
        body = weather.geo_response(self.fetch, "Nowhere", regional.settings(q(region="eu", lang="de")))
        self.assertIn("ERR|Kein Ort gefunden", body)

    def test_forecast_us(self):
        s = regional.settings(q(region="us"))
        lines = weather.weather_response(self.fetch, 33.66, -95.56, "Paris, Texas, US", s).splitlines()
        self.assertEqual(lines[1], "LOC|Paris, Texas, US")
        now = lines[2].split("|")
        self.assertEqual(now[:4], ["NOW", "rain", "53F", "Light rain"])
        self.assertEqual(now[4:], ["feels like 48F", "wind NW 10 mph", "humidity 81%", "updated 2:15 PM"])
        self.assertEqual(lines[3], "GUST|gusts 21 mph")
        days = [ln.split("|") for ln in lines if ln.startswith("DAY|")]
        self.assertEqual(len(days), 3)
        self.assertEqual(days[0], ["DAY", "cloud", "Sat 11/7", "51F", "40F", "Overcast", "0.00 in", "10%"])
        self.assertEqual(days[2][1], "storm")

    def test_forecast_days_from_today(self):
        s = regional.settings(q(region="us"))
        lines = weather.weather_response(self.fetch, 33.66, -95.56, "Paris, Texas, US", s, days=15).splitlines()
        days = [ln.split("|") for ln in lines if ln.startswith("DAY|")]
        self.assertEqual(len(days), 4)                  # all the forecast has (the fake one: 4 days)
        self.assertEqual(days[0][2], "Fri 11/6")        # today first
        self.assertEqual(days[1][2], "Sat 11/7")

    def test_forecast_europe(self):
        s = regional.settings(q(region="eu", lang="fr"))
        lines = weather.weather_response(self.fetch, 48.85, 2.35, "Paris, Ile-de-France, FR", s).splitlines()
        self.assertEqual(lines[2].split("|")[:4], ["NOW", "rain", "11C", "Pluie faible"])
        self.assertIn("vent NO 16 km/h", lines[2])
        self.assertIn("mis a jour 14:15", lines[2])
        day = lines[5].split("|")
        self.assertEqual(day[:5], ["DAY", "sun", "dim 8.11.", "9C", "-1C"])

    def test_forecast_polish_and_czech(self):
        for lang, desc, label, day in (("pl", "Slaby deszcz", "wiatr NW 16 km/h", "ndz 8.11."),
                                       ("cs", "Slaby dest", "vitr SZ 16 km/h", "ne 8.11.")):
            s = regional.settings(q(region="eu", lang=lang))
            lines = weather.weather_response(self.fetch, 52.23, 21.01, "Warszawa, PL", s).splitlines()
            self.assertEqual(lines[2].split("|")[3], desc)
            self.assertIn(label, lines[2])
            self.assertEqual(lines[5].split("|")[2], day)
        body = weather.geo_response(self.fetch, "Nikde", regional.settings(q(region="eu", lang="cs")))
        self.assertIn("ERR|Misto nenalezeno", body)

    def test_every_condition_in_every_language(self):
        for code, (icon, names) in weather._WMO.items():
            self.assertEqual(set(names), set(regional.LANGS), code)

    def test_wind_direction_and_calm(self):
        s = regional.settings(q(region="eu", lang="de"))
        self.assertEqual(weather.wind_text(12, 90, s), "O 12 km/h")
        self.assertEqual(weather.wind_text(12, 350, s), "N 12 km/h")
        self.assertEqual(weather.wind_text(0.4, 200, s), "Windstille")
        for lang, (points, calm) in weather._COMPASS.items():
            self.assertEqual(len(points.split()), 8, lang)

    def test_night_icon(self):
        self.assertEqual(weather.describe(0, 0, "en")[0], "moon")
        self.assertEqual(weather.describe(0, 1, "en")[0], "sun")


def make_cvt(name, klass, info, data, vlir=False):
    entry = bytearray(254)
    entry[0] = 0x83
    entry[3:19] = name.encode().ljust(16, b"\xa0")
    entry[21] = 1 if vlir else 0
    entry[22] = 6
    entry[30:58] = (b"PRG" if vlir else b"SEQ") + b" formatted GEOS file V1.0"
    header = bytearray(254)
    header[packages.H_CLASS:packages.H_CLASS + len(klass)] = klass.encode()
    header[packages.H_INFO:packages.H_INFO + len(info)] = info.encode()
    if vlir:
        recs = bytearray(254)
        recs[0:4] = bytes([2, 100, 1, 50])
        return bytes(entry + header + recs + bytes(3 * 254))
    return bytes(entry + header + data)


def _team(tid, abbr, name, side, score, lines=()):
    return {"homeAway": side, "score": score, "team": {"id": tid, "abbreviation": abbr, "displayName": name},
            "linescores": [{"displayValue": str(v)} for v in lines]}


def _event(eid, date, state, detail, away, home):
    return {"id": eid, "date": date,
            "status": {"type": {"state": state, "name": "STATUS_SCHEDULED" if state == "pre" else "STATUS_FINAL",
                                "shortDetail": detail, "detail": detail}},
            "competitions": [{"competitors": [home, away]}]}


class TestScores(unittest.TestCase):
    """ESPN's answers made up, for a day-by-day league (NHL), a matchday one (soccer) and a weekly one (NFL)"""
    NOW = datetime.datetime(2026, 11, 18, 23, 0, tzinfo=datetime.timezone.utc)     # 18:00 in New York

    def setUp(self):
        nhl = scores.API + "hockey/nhl/scoreboard"
        epl = scores.API + "soccer/eng.1/scoreboard"
        nfl = scores.API + "football/nfl/scoreboard"
        mlb = scores.API + "baseball/mlb/scoreboard"
        bos, la = _team("1", "BOS", "Boston Bruins", "home", "0"), _team("8", "LA", "Los Angeles Kings", "away", "3")
        self.answers = {
            nhl: {"leagues": [{"calendarType": "day", "calendar": ["2026-11-17T08:00Z", "2026-11-18T08:00Z"]}],
                  "day": {"date": "2026-11-18"},
                  "events": [_event("2", "2026-11-19T00:00Z", "pre", "11/18 - 7:00 PM EST",
                                    _team("8", "LA", "", "away", "0"), _team("1", "BOS", "", "home", "0"))]},
            nhl + "?dates=20261117": {"events": [_event("1", "2026-11-18T00:00Z", "post", "Final", la, bos)]},
            epl: {"leagues": [{"calendarType": "day", "calendar": ["2026-11-08T08:00Z", "2026-11-21T08:00Z"]}],
                  "events": []},
            epl + "?dates=20261121": {"events": [_event("5", "2026-11-21T15:00Z", "pre", "Sat",
                                                       _team("3", "FUL", "", "away", "0"),
                                                       _team("4", "MNC", "", "home", "0"))]},
            nfl: {"leagues": [{"calendarType": "list"}],
                  "events": [_event("7", "2026-11-20T01:15Z", "pre", "Thu", _team("5", "IND", "", "away", "0"),
                                    _team("6", "HOU", "", "home", "0"))]},
            nfl + "?dates=20261116": {"events": [_event("6", "2026-11-17T01:15Z", "post", "Final",
                                                       _team("9", "CIN", "", "away", "20"),
                                                       _team("10", "WSH", "", "home", "17"))]},
            mlb: {"leagues": [{"calendarType": "day", "calendar": ["2026-10-28T07:00Z"]}], "events": []},
            scores.API + "hockey/nhl/summary?event=1": {
                "header": {"competitions": [{"date": "2026-11-18T00:00Z", "status": {"type": {
                    "state": "post", "shortDetail": "Final"}},
                    "competitors": [_team("1", "BOS", "Boston Bruins", "home", "0", (0, 0, 0)),
                                    _team("8", "LA", "Los Angeles Kings", "away", "3", (1, 1, 1))]}]},
                "plays": [{"scoringPlay": True, "period": {"number": 1}, "clock": {"displayValue": "15:46"},
                           "team": {"id": "8"}, "text": "Mats Zuccarello Goal (2) Wrist Shot"},
                          {"scoringPlay": False, "text": "Faceoff"}],
                "gameInfo": {"venue": {"fullName": "TD Garden"}}},
        }
        self.leagues = [
            {"id": "nhl", "name": "NHL", "path": "hockey/nhl", "sport": "hockey", "kind": "na", "regions": ["us"],
             "order": 30},
            {"id": "mlb", "name": "MLB", "path": "baseball/mlb", "sport": "baseball", "kind": "na",
             "regions": ["us"], "order": 40},
            {"id": "nfl", "name": "NFL", "path": "football/nfl", "sport": "football", "kind": "na",
             "regions": ["us"], "order": 10},
            {"id": "epl", "name": "Premier League", "path": "soccer/eng.1", "sport": "soccer", "kind": "soccer",
             "regions": ["uk", "us"], "order": 60},
        ]

    def fetch(self, url, ttl=None):
        if url not in self.answers:
            return json.dumps({"code": 400}).encode()
        return json.dumps(self.answers[url]).encode()

    def test_menu_has_leagues_in_season_with_counts_only(self):
        body = scores.scores_response(self.fetch, self.leagues, "nhl", regional.settings(q(region="us")), self.NOW)
        lines = body.splitlines()
        self.assertEqual([ln for ln in lines if ln.startswith("LG|")],
                         ["LG|nfl|NFL|2", "LG|nhl|NHL|2", "LG|epl|Premier League|1"])    # no MLB: out of season
        self.assertIn("LEAGUE|nhl|NHL|11/18 6:00 PM|ET", lines)
        # only the NHL's games: the other leagues' scores aren't sent
        self.assertFalse([ln for ln in lines if "CIN" in ln or "MNC" in ln])

    def test_day_league_yesterday_and_today(self):
        body = scores.scores_response(self.fetch, self.leagues, "nhl", regional.settings(q(region="us")), self.NOW)
        games = body.splitlines()[body.splitlines().index("LEAGUE|nhl|NHL|11/18 6:00 PM|ET") + 1:]
        self.assertEqual(games, ["DAY|Tue 11/17", "G|1|LA|3|-|0|BOS|Final",
                                 "DAY|Wed 11/18", "G|2|LA||@||BOS|7:00 PM"])

    def test_soccer_home_first_and_weekly_league_with_last_days(self):
        uk = scores.scores_response(self.fetch, self.leagues, "epl", regional.settings(q(region="uk")), self.NOW)
        self.assertIn("G|5|MNC||v||FUL|15:00", uk.splitlines())
        us = scores.scores_response(self.fetch, self.leagues, "nfl", regional.settings(q(region="us")), self.NOW)
        self.assertIn("G|6|CIN|20|-|17|WSH|Final", us.splitlines())     # last Monday's, the list moved on
        self.assertIn("G|7|IND||@||HOU|8:15 PM", us.splitlines())

    def test_unknown_league_gives_the_first(self):
        body = scores.scores_response(self.fetch, self.leagues, "xyz", regional.settings(q(region="us")), self.NOW)
        self.assertIn("LEAGUE|nfl|NFL|11/18 6:00 PM|ET", body.splitlines())

    def test_game_page(self):
        body = scores.game_response(self.fetch, self.leagues, "nhl", "1", regional.settings(q(region="us")),
                                    self.NOW)
        self.assertEqual(body.splitlines(), [
            "GAME|1", "HEAD|Los Angeles Kings|3|-|0|Boston Bruins|Final|Tue 11/17 7:00 PM ET",
            "COLS||1|2|3|T", "ROW|LA|1|1|1|3", "ROW|BOS|0|0|0|0",
            "SEC|Scoring", "TXT|1st 15:46 LA Mats Zuccarello Goal (2) Wrist Shot", "SEC|Where", "TXT|TD Garden"])
        with self.assertRaises(ValueError):
            scores.game_response(self.fetch, self.leagues, "nhl", "1;x", regional.settings(q(region="us")))


class TestPackages(unittest.TestCase):
    def test_index(self):
        with tempfile.TemporaryDirectory() as d:
            write(os.path.join(d, "headlines.cvt"), make_cvt("Headlines", "Headlines   V1.0", "Headlines", b"x" * 600))
            write(os.path.join(d, "big.cvt"), make_cvt("Big", "Big V2.1", "A VLIR app", b"", vlir=True))
            write(os.path.join(d, "junk.cvt"), b"not a convert file")
            write(os.path.join(d, "packages.toml"),
                '[package.headlines]\ncategory = "Internet"\ndescription = "Headlines from the news"\n')
            p = packages.Packages(d)
            lines = p.index_response().splitlines()
            self.assertEqual(lines[0], "INDEX|1")
            self.assertEqual(lines[1], "PKG|headlines.cvt|Headlines|Headlines   V1.0|4|Internet|Headlines from the news")
            self.assertEqual(lines[2], "PKG|big.cvt|Big|Big V2.1|5|Other|A VLIR app")
            self.assertEqual(len(lines), 3)
            self.assertIsNotNone(p.file("HEADLINES.CVT"))
            self.assertIsNone(p.file("../serve.py"))


class TestService(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        feeds = os.path.join(self.tmp.name, "feeds.toml")
        write(feeds, '[[feed]]\nid = "bbc"\nname = "BBC News"\nurl = "https://x/bbc"\n'
                               'regions = ["uk"]\nlang = "en"\n')
        self.calls = []

        def fetch(url):
            self.calls.append(url)
            if "geocoding" in url:
                return json.dumps(GEO)
            if "forecast" in url:
                return json.dumps(FORECAST)
            return RSS
        self.svc = app.Service(feeds, self.tmp.name, fetch)

    def tearDown(self):
        self.tmp.cleanup()

    def test_scores_off(self):
        # serve.py without --scores: an answer at once, ESPN not asked
        svc = app.Service(os.path.join(self.tmp.name, "feeds.toml"), self.tmp.name, self.svc.fetch, scores_on=False)
        for path in ("/v1/scores", "/v1/game"):
            st, _, body = svc.handle(path, "league=nfl&id=1&region=us")
            self.assertEqual((st, body), (404, b"ERR|No scores on this server\n"))
        self.assertEqual(self.calls, [])

    def test_routes(self):
        self.assertEqual(self.svc.handle("/v1/ping", "")[2], b"OK|1\n")
        st, _, body = self.svc.handle("/v1/headlines", "region=uk&src=bbc")
        self.assertEqual(st, 200)
        self.assertTrue(body.startswith(b"HEADLINES|1\nSRC|bbc|BBC News\nFEED|bbc|"))
        st, _, body = self.svc.handle("/v1/weather", "lat=48.853&lon=2.349&name=Paris&region=eu")
        self.assertEqual(st, 200)
        self.assertIn(b"NOW|rain|11C|", body)
        # GEOS-1: the bytes 128 on, and a place name sent back in them (or in UTF-8, from a browser)
        o, l = charset.codes("pl")["ó"], charset.codes("pl")["ł"]
        st, _, body = self.svc.handle("/v1/weather", f"lat=50.06&lon=19.94&name=Krak%{o:02X}w&region=eu&lang=pl"
                                                      "&charset=geos1")
        self.assertIn(b"LOC|Krak" + bytes([o]) + b"w\n", body)
        self.assertIn(b"NOW|rain|11C|S" + bytes([l]) + b"aby deszcz|", body)
        st, _, body = self.svc.handle("/v1/weather", "lat=50.06&lon=19.94&name=Krak%C3%B3w&region=eu&lang=pl")
        self.assertIn(b"LOC|Krakow\n", body)
        self.assertEqual(self.svc.handle("/v1/weather", "lat=99&lon=0")[0], 400)
        self.assertEqual(self.svc.handle("/v1/weather", "lat=x")[0], 400)
        self.assertEqual(self.svc.handle("/v1/nope", "")[0], 404)
        self.assertEqual(self.svc.handle("/v1/pkg/nothing.cvt", "")[0], 404)

    def test_platforms(self):
        os.mkdir(os.path.join(self.tmp.name, "atari"))
        write(os.path.join(self.tmp.name, "atari", "headlines.cvt"), make_cvt("Headlines", "Headlines V1.0", "x", b"x" * 300))
        st, _, body = self.svc.handle("/v1/index", "platform=atari")
        self.assertEqual(st, 200)
        self.assertIn(b"PKG|headlines.cvt|Headlines|", body)
        self.assertEqual(self.svc.handle("/v1/index", "")[0], 200)              # atari unless told
        self.assertEqual(self.svc.handle("/v1/pkg/headlines.cvt", "platform=atari")[0], 200)
        self.assertEqual(self.svc.handle("/v1/index", "platform=c64")[0], 404)  # nothing for it yet
        self.assertEqual(self.svc.handle("/v1/index", "platform=../atari")[0], 404)

    def test_cache(self):
        self.svc.handle("/v1/headlines", "region=uk")
        self.svc.handle("/v1/headlines", "region=uk")
        self.assertEqual(len(self.calls), 1)

    def test_upstream_failure(self):
        def broken(url):
            raise OSError("down")
        self.svc.raw_fetch = broken
        st, _, body = self.svc.handle("/v1/geo", "q=Paris")
        self.assertEqual(st, 502)
        self.assertTrue(body.startswith(b"ERR|"))

    def test_stale_answer_when_upstream_fails(self):
        q = "lat=48.853&lon=2.349&name=Paris&region=eu"
        st, _, fresh = self.svc.handle("/v1/weather", q)
        self.assertEqual(st, 200)

        def broken(url):
            raise OSError("down")
        self.svc.raw_fetch = broken
        cache = self.svc.cache
        for k, (due, value, fetched) in list(cache.data.items()):      # due again, 10 minutes old
            cache.data[k] = (due - 600, value, fetched - 600)
        self.assertEqual(self.svc.handle("/v1/weather", q), (st, _, fresh))
        for k, (due, value, fetched) in list(cache.data.items()):      # older than STALE: not served
            cache.data[k] = (due, value, fetched - app.STALE)
        self.assertEqual(self.svc.handle("/v1/weather", q)[0], 502)


if __name__ == "__main__":
    unittest.main()
