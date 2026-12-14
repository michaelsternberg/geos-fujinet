# The GEOS FujiNet apps' server

Headlines, Weather, Scores, FujiNet Reader, FujiNet Books and the GEOS Store (../apps) ask this server, not the
news sites, weather, sports and book services themselves: it fetches the feeds, Open-Meteo, ESPN and Project
Gutenberg's books, and answers the 6502 with short ASCII lines it can show as they
are. A feed or API that changes is then fixed here, not on every Atari's disk.

Python 3.11 or later, its standard library, and Pillow for Headlines' pictures (`pip install pillow`, or
`apt install python3-pil`; without it everything else works and the lists name no pictures).

    python3 server/serve.py --port 8089                 # http://localhost:8089, what FujiNet-PC tests use
    python3 -m unittest discover -s server/tests        # the tests (no network)

## What it answers

Plain 7-bit ASCII (with `charset=geos1` also the language's GEOS-1 codes 128-158, below), one record per line,
fields separated by `|` (`geosnet/app.py`):

| Request | Answer |
|---|---|
| `GET /v1/ping` | `OK\|1` |
| `GET /v1/headlines?src=bbc&n=15&<settings>[&pics=1][&max=5119]` | `HEADLINES\|1`, `SRC\|id\|name` (the region's sources), `FEED\|id\|name\|updated`, `ITEM\|headline\|when\|summary[\|picture]` (pics=1: the item's picture's id, or empty; max: the items that don't fit the app's room left out) |
| `GET /v1/reader/...` | the FujiNet Reader's feeds ([Feed reader](#feed-reader)) |
| `GET /v1/picture?id=..&w=288&h=190&bytes=4800&par=857&max=5000` | `PIC\|cards\|height\|bytes` then the picture, a GEOS compacted bitmap; `BIG\|bytes` (more room needed); `ERR\|message` ([Pictures](#pictures)) |
| `GET /v1/geo?q=Paris&lang=en` | `GEO\|1`, `PLACE\|lat\|lon\|name, region, country` |
| `GET /v1/weather?lat=..&lon=..&name=..[&days=N]&<settings>` | `WX\|1`, `LOC`, `NOW\|icon\|temp\|desc\|feels\|wind (from where, e.g. NW)\|humidity\|updated`, `GUST\|gusts`, `DAY\|icon\|day\|high\|low\|desc\|precip\|chance` for N days from today (at most 16; without `days` the 3 after today, as Weather 1.0 asks) |
| `GET /v1/scores?league=nhl&<settings>` | `SCORES\|1`, `LG\|id\|name\|games` (the region's leagues in season), `LEAGUE\|id\|name\|updated\|time zone`, `DAY\|date`, `G\|game id\|team\|score\|@, v or -\|score\|team\|status`: the one league's games only |
| `GET /v1/game?league=nhl&id=<game id>&<settings>` | `GAME\|1`, `HEAD\|team\|score\|sep\|score\|team\|status\|when`, `COLS` and `ROW`s (the line score), `SEC\|heading` and its `TXT\|line`s (scoring, leaders, where) |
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

## Pictures

A feed item's picture (`geosnet/picture.py`): Media RSS's (the smallest of its sizes at least 288 pixels wide), an
image enclosure, or the first `<img>` in its text (not emoji or 1-pixel trackers; a picture on 3 or more of a feed's
items is its banner or logo, and dropped). A list with `pics=1` names each by an id; `/v1/picture` takes only
those ids, never a URL, so the server fetches only images its own feeds link to. The list's pictures are fetched
in the background while the app shows the list (3 at a time), and kept with their bitmaps for 10 minutes.

The bitmap: grey, scaled the same across and down for the app's pixel shape (`par`: an NTSC Atari's pixels are
6/7 as wide as high, a PAL one's a little wider; the app reads which it is from GTIA), as big as `w`, `h` and
`bytes` allow, never cropped; its contrast evened out (half the picture, half its histogram equalised: dark or
flat photos come out readable without equalising's harshness; skipped for a picture of a few flat colours: a
logo, a diagram, a screenshot), sharpened a little and dithered with Bill Atkinson's dither, in GEOS's compacted
form (BitmapUp's). About 30 ms of the server's time; fetching the image is the slow part. A JPEG is decoded at a
reduced size; other images over 16 megapixels are refused.

## Feed reader

For the FujiNet Reader (`apps/reader`, being built): the feeds a user subscribes to, blogs and podcasts above all
(`geosnet/reader.py`; its requests are in its docstring). `reader.toml` holds the feeds offered to start with.

- **Feeds by id:** FujiNet's addresses are short (256 characters), so a request names feeds by 8 hex digits of their
  address's hash. The server learns an id's address when it hands the id out. A server that doesn't know an id
  (restarted, or the other machine) answers `UNKNOWN|id`; the app then sends the feed's address to `find` again.
- **Find:** a site's address (`atariprojects.org`) or a feed's. The page's own feed links come first (not its
  comments' feed), then the usual places (`/feed/`, `/rss.xml`, Blogger's `/feeds/posts/default`...).
- **Counts:** up to 16 feeds a request, each with the newest post the app has seen; fetched at once (6 at a time).
- **Posts:** the whole post when the feed has it (RSS's `content:encoded`, Atom's `content`), else its
  description, as headings, paragraphs and pictures in order, in pages that end between paragraphs. Only a
  page's pictures are named (and fetched).
- **The newest 30 posts** of a feed are kept, parsed, for 15 minutes; a feed is read as it arrives, not whole.

Every fetch (a feed's, a picture's, Headlines' too) goes only to public internet addresses (`app.py`
`web_fetch`): not this machine, its network, link-local or a cloud's metadata service, checked on each
connection (a redirect's too), so a feed someone names can't make the server reach its own network; at most 12MB.

## Scores

**Off by default** (`serve.py --scores` or `SCORES=1` turns it on): ESPN's API answers a server at home, but its CDN
(Akamai) refuses data-centre addresses with 403, fly.io's among them (found in December 2026). Without it,
`/v1/scores` and `/v1/game` answer `ERR|No scores on this server`. The Scores app is built (`apps/scores`) but
is neither on the disk nor in the GEOS Store.

`leagues.toml`: per region, from ESPN's public site API (`site.api.espn.com`, no key, but unofficial: it can change
without notice, and its terms are unclear). A league is offered only while it has games around today: a day's
league (NBA, NHL, MLB) its last game day's results and today's games (or the next day's); football (soccer) the
matchdays from 3 days ago to 5 ahead; a weekly one (NFL, the UEFA cups) its current list and the last 3 days'
results. Times are in the region's time zone (ET, UK, CET: zoneinfo, or a fixed offset without it). Only the
league asked for is sent, so another league's results stay unseen; the menu has its name and number of games.
No Polish or Czech league: ESPN has none.

### A game's page

A double click on a game (or RETURN on the one selected) asks `/v1/game` for it, from ESPN's summary of the
game (kept 60 seconds, so a game being played is at most a minute behind). The page, top to bottom:

- the teams' full names and their scores, the game's status (final, the period or inning being played) and when
  it starts or started, in the region's time zone
- the line score: each team's points per period (quarter, period, inning or half), numbered 1, 2, 3...; OT for
  overtime and SO for a hockey shootout; then the total (T)
- **Scoring**: each scoring play, its period, clock and team (baseball's without a clock), at most 30; football
  (soccer)'s is **Goals and red cards**: the minute, the team, a goal, own goal, penalty or red card and the
  player. Basketball has none (too many baskets): its leaders tell the game
- **Leaders** (basketball, American football, baseball): each team's best in up to three of its statistics;
  before the game, **Season leaders**
- **Where**: the stadium or arena

A game not yet played has no scores or status: the teams, when, the season leaders and where. Long lines are
broken at spaces to fit the window; ↑ and ↓ (or the scroll bar) scroll a long page, and a click, RETURN, ESC or
the space bar go back to the scores. Names are in the app's language's letters, as Headlines' are.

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

These steps are for running your own copy on fly.io. `fly.toml` names the public server's app, `geos-fujinet`,
which only its maintainer can deploy: change `app` to a name of your own first. (fly.io is closing some regions in
early 2027; Ashburn, `iad`, and Frankfurt, `fra`, stay.)

    make packages FN_SERVER=N:HTTPS://<app>.fly.dev      # the Store's programs, built for that server
    python3 tools/books_fetch.py                         # Books' library: server/books.db, which the image needs
    cd server
    fly launch --no-deploy --copy-config        # once, with your app name in fly.toml
    fly deploy
    fly scale count 1 --region iad,fra    # one machine in each region

Then build the disk for that server: `make -C platforms/atari FN_SERVER=N:HTTPS://<app>.fly.dev`. Headlines, Weather, Scores and the
GEOS Store also have "options", "server..." to change it (kept in FujiNet Prefs).
