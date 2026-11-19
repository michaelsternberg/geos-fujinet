# The GEOS FujiNet apps' server

Headlines, Weather and the GEOS Store (../apps) ask this server, not the news sites and weather services
themselves: it fetches the feeds and Open-Meteo, and answers the 6502 with short ASCII lines it can show as they
are. A feed or API that changes is then fixed here, not on every Atari's disk.

Python 3.11 or later, its standard library only.

    python3 server/serve.py --port 8089                 # http://localhost:8089, what FujiNet-PC tests use
    python3 -m unittest discover -s server/tests        # the tests (no network)

## What it answers

Plain 7-bit ASCII (with `charset=geos1` also the language's GEOS-1 codes 128-158, below), one record per line,
fields separated by `|` (`geosnet/app.py`):

| Request | Answer |
|---|---|
| `GET /v1/ping` | `OK\|1` |
| `GET /v1/headlines?src=bbc&n=15&<settings>` | `HEADLINES\|1`, `SRC\|id\|name` (the region's sources), `FEED\|id\|name\|updated`, `ITEM\|headline\|when\|summary` |
| `GET /v1/geo?q=Paris&lang=en` | `GEO\|1`, `PLACE\|lat\|lon\|name, region, country` |
| `GET /v1/weather?lat=..&lon=..&name=..[&days=N]&<settings>` | `WX\|1`, `LOC`, `NOW\|icon\|temp\|desc\|feels\|wind (from where, e.g. NW)\|humidity\|updated`, `GUST\|gusts`, `DAY\|icon\|day\|high\|low\|desc\|precip\|chance` for N days from today (at most 16; without `days` the 3 after today, as Weather 1.0 asks) |
| `GET /v1/index?platform=atari` | `INDEX\|1`, `PKG\|file\|name\|class\|blocks\|category\|description` |
| `GET /v1/pkg/<file>.cvt?platform=atari` | a GEOS convert file |

`<settings>` are the apps' FujiNet Prefs: `region` (us, ca, uk, eu) picks a preset of everything else, and each
can be set on its own: `temp` (c, f), `wind` (kmh, mph, ms), `precip` (mm, in), `datefmt` (mdy 11/6, dmy 6/11,
dmy. 6.11., ymd 11-06), `clock` (12, 24), `lang` (en, de, fr, es, it, pl, cs). The presets (`geosnet/regional.py`):

| region | temperature | wind | rain | date | clock |
|---|---|---|---|---|---|
| us | F | mph | in | 11/6 | 12 hour |
| ca | C | km/h | mm | 11-06 | 12 hour |
| uk | C | mph | mm | 6/11 | 24 hour |
| eu | C | km/h | mm | 6.11. | 24 hour |

GEOS's system font is 7-bit ASCII: letters with accents and other characters are spelled out per language
(`geosnet/text.py`: ä ae, ß ss, é e, ø o or oe, curly quotes and dashes plain, € EUR, ° deg). An app with the
disk's "FujiNet Fonts" asks for `charset=geos1`: then the letters and signs of its language's set
(`geosnet/charset.py`, up to 31) come as codes 128-158 its font has, and the rest as before. A place name the
Weather app sends back (`name=`) comes in those codes too, or in UTF-8 from a browser.

## News sources

`feeds.toml`: per region and language (the Headlines app's "edition"), RSS 2.0, RSS 1.0 or Atom; tech news
(Ars Technica, Hackaday) in every region. Only headlines, the feeds' own short summaries, the source and the time
are shown, no article text.

## Weather

[Open-Meteo](https://open-meteo.com) for places (a name or a postal code; a name many places have gives the app a
list to pick from: Paris, France or Paris, Texas) and forecasts, no key needed. Times are the place's own.
Open-Meteo is free for non-commercial use; keep its credit in the Weather app's info box.

## The GEOS Store's programs

`packages/<platform>/` (atari, later c64, apple2...): `.cvt` files and `packages.toml` (category and description
per file); a platform without a folder gets "no programs". `make -C platforms/atari packages` copies the apps and
geos-atari's programs that aren't on the disk (games, calculators, desk accessories) and its fonts from its
`ramdisk/` to `packages/atari` (the list: `SAMPLES` in platforms/atari/Makefile).
The Store offers an update when a program's GEOS class (its name and version, "Headlines   V1.2") changes.

## Privacy

The log has the time, the request's path and its status: no client addresses and no query strings (places
people look up). Upstream answers are cached by URL for 10 minutes, so many Ataris asking for the same feed make
one request.

## Deploying

`Dockerfile` and `fly.toml` (fly.io): one machine in North America and one in Europe behind one hostname.

    make -C platforms/atari packages
    cd server
    fly launch --no-deploy --copy-config        # once, with your app name in fly.toml
    fly deploy
    fly scale count 2 --region iad,ams

Then build the disk for that server: `make -C platforms/atari FN_SERVER=N:HTTPS://<app>.fly.dev`. Headlines, Weather and the
GEOS Store also have "options", "server..." to change it (kept in FujiNet Prefs).
