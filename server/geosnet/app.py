"""The HTTP server for the GEOS FujiNet apps (Headlines, Weather, Scores, GEOS Store).

    GET /v1/ping                                    OK|1
    GET /v1/headlines?src=bbc&region=uk&lang=en&n=15[&pics=1][&max=5119]     headlines.py
    GET /v1/picture?id=3f2a9c01d4&w=288&h=190&bytes=4800&par=857&max=5000   picture.py: a picture a list named
                                                    (&y=&rows=: a piece of a tall one)
    GET /v1/geo?q=Paris&lang=en                     weather.py: places
    GET /v1/weather?lat=48.85&lon=2.35&name=Paris&region=eu&temp=c&wind=kmh&clock=24&datefmt=dmy.&lang=fr
    GET /v1/scores?league=nhl&region=us             scores.py: a league's games (and the region's in season)
    GET /v1/game?league=nhl&id=401892728&region=us  scores.py: a game's line score, scoring, leaders
                                                    (only with serve.py --scores: ESPN's API refuses data-centre
                                                    addresses, fly.io's among them, with 403)
    GET /v1/reader/defaults, find?url=, counts?f=, items?id=, post?id=&key=      reader.py: the FujiNet Reader's
                                                    feeds (the user's own: fetched with safe_fetch)
    GET /v1/reader/printout?id=&key=&page=&w=80&h=94...  printout.py: a post printed with its pictures (bytes)
    GET /v1/books/list?from=&n=[&sort=title]        books.py: FujiNet Books' library (books.toml): a window of
        [&author=<n>|&ids=<id>,..], authors,        its works (one author's, the shelf's), its authors, a work's
        info?id=, toc?id=, marks?id=&at=<pos>,..,   details, its contents, its bookmarks' pages and its pages
        page?id=&p=|pos=
        (&w=&lines=&font=&lang=: the page's layout) (their EPUBs in books.db, BOOKS_DB)
    GET /v1/index?platform=atari                    packages.py (the platform's programs, packages/<platform>/)
    GET /v1/pkg/<file>.cvt?platform=atari           a package

Everything but the packages and the pictures is plain 7-bit ASCII text, one record per line (\\n), fields separated by |.
Upstream answers are cached by URL; requests are logged without client addresses or query strings (no places).
When an upstream source fails, the last answer it gave for that URL is served if it's under STALE old (a forecast
says when it was made: "updated ..."), and the failure is logged (its error, never the URL: it has places in it).
"""

import concurrent.futures
import gzip
import http.client
import http.server
import ipaddress
import os
import re
import socket
import ssl
import threading
import time
import tomllib
import urllib.parse
import urllib.request

from . import books, charset, headlines, picture, printout, reader, regional, scores, weather
from .packages import Packages
from .text import record

USER_AGENT = "geosnet/1.0 (GEOS FujiNet apps server)"
STALE = 6 * 3600        # seconds: how old an answer can be and still be served when its source fails


def log(text):
    print(f"{time.strftime('%d/%b/%Y %H:%M:%S')} {text}", flush=True)


def why(e):
    """an exception, briefly, for the log"""
    return f"{type(e).__name__}: {getattr(e, 'reason', None) or e}"


class Cache:
    """URL -> body, for a while, so that many Ataris don't fetch the same feed again and again. An answer is kept
    after it's due to be fetched again: if fetching fails, it's served instead while it's under `stale` old."""

    def __init__(self, ttl=600, size=500, stale=STALE):
        self.ttl, self.size, self.stale = ttl, size, stale
        self.data = {}          # key: (when to fetch it again, value, when it was fetched)
        self.lock = threading.Lock()

    def get(self, key, make, ttl=None):
        now = time.monotonic()
        with self.lock:
            hit = self.data.get(key)
            if hit and hit[0] > now:
                return hit[1]
        try:
            value = make()
        except Exception as e:
            if hit and now - hit[2] <= self.stale:
                log(f"upstream failed ({why(e)}): an answer {int(now - hit[2]) // 60} min old served instead")
                return hit[1]
            raise
        with self.lock:
            if len(self.data) >= self.size:
                for k in sorted(self.data, key=lambda k: self.data[k][0])[:self.size // 4]:
                    del self.data[k]
            self.data[key] = (now + (ttl or self.ttl), value, now)
        return value


def place_name(raw, lang):
    """A name sent back to us, its bytes as Latin-1 characters: UTF-8 (a browser's), or else an app's GEOS-1."""
    try:
        return raw.encode("latin-1").decode("utf-8")
    except UnicodeError:
        return charset.decode(raw, lang)


MAX_FETCH = 12 * 1024 * 1024    # the most bytes fetched (a podcast's feed of 600 episodes is 6MB)


class NotPublic(OSError):
    """an address that isn't on the public internet"""


def _public(host, port):
    """host's first address on the public internet (not this machine, its network, link-local, a cloud's metadata
    service...): the one connected to, so that a name can't resolve differently between the check and the
    connection"""
    for family, _, _, _, addr in socket.getaddrinfo(host, port, type=socket.SOCK_STREAM):
        ip = ipaddress.ip_address(addr[0])
        if ip.is_global and not ip.is_multicast:
            return addr[:2]
    raise NotPublic(f"{host} isn't a public address")


class _PublicHTTP(http.client.HTTPConnection):
    def connect(self):
        self.sock = socket.create_connection(_public(self.host, self.port), self.timeout)


class _PublicHTTPS(http.client.HTTPSConnection):
    def connect(self):
        sock = socket.create_connection(_public(self.host, self.port), self.timeout)
        self.sock = self._context.wrap_socket(sock, server_hostname=self.host)


class _PublicHTTPHandler(urllib.request.HTTPHandler):
    def http_open(self, req):
        return self.do_open(_PublicHTTP, req)


class _PublicHTTPSHandler(urllib.request.HTTPSHandler):
    def https_open(self, req):
        return self.do_open(_PublicHTTPS, req, context=self._context)


def _opener():
    """http and https only (no file:, ftp:, data:), no proxies, every connection (a redirect's too) to a public
    address"""
    o = urllib.request.OpenerDirector()
    for h in (urllib.request.UnknownHandler(), urllib.request.HTTPDefaultErrorHandler(),
              urllib.request.HTTPRedirectHandler(), urllib.request.HTTPErrorProcessor(), _PublicHTTPHandler(),
              _PublicHTTPSHandler(context=ssl.create_default_context())):
        o.add_handler(h)
    return o


_OPENER = _opener()


def web_fetch(url, timeout=10):
    """a URL's body: only from the public internet (feeds people name, and the pictures in them, can't make the
    server reach its own network), at most MAX_FETCH bytes"""
    req = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
    with _OPENER.open(req, timeout=timeout) as r:
        data = r.read(MAX_FETCH + 1)
    if len(data) > MAX_FETCH:
        raise ValueError("too big")
    if data[:2] == b"\x1f\x8b":     # gzip, asked for or not (ESPN's API)
        data = gzip.decompress(data)
    return data


class Service:
    def __init__(self, feeds_path, packages_dir, fetch=web_fetch, ttl=600, leagues_path=None, scores_on=True):
        with open(feeds_path, "rb") as f:
            self.feeds = tomllib.load(f).get("feed", [])
        leagues_path = leagues_path or os.path.join(os.path.dirname(feeds_path), "leagues.toml")
        self.leagues = scores.load_leagues(leagues_path) if os.path.exists(leagues_path) else []
        self.scores_on = scores_on
        self.packages_dir = packages_dir
        self.platforms = {}
        self.cache = Cache(ttl)
        self.raw_fetch = fetch
        # pictures: their images (and the bitmaps made of them) in a cache of their own, smaller (they're big);
        # a list's pictures are fetched while the app shows the list, a few at a time
        self.pictures = Cache(ttl, size=120)
        self.picture_names = picture.Names()
        self.prefetch = concurrent.futures.ThreadPoolExecutor(max_workers=3, thread_name_prefix="picture")
        # the Reader's feeds: parsed (their newest posts), the ids handed out, the defaults offered
        self.feed_cache = Cache(max(ttl, 900), size=80)
        self.feed_ids = reader.Registry()
        reader_path = os.path.join(os.path.dirname(feeds_path), "reader.toml")
        self.reader_defaults = []
        if os.path.exists(reader_path):
            with open(reader_path, "rb") as f:
                self.reader_defaults = tomllib.load(f).get("feed", [])
        for d in self.reader_defaults:
            self.feed_ids.add(d["url"], fixed=True)
        self.feed_pool = concurrent.futures.ThreadPoolExecutor(max_workers=6, thread_name_prefix="feed")
        # FujiNet Books: books.toml's works, fetched into books.db (tools/books_fetch.py)
        here = os.path.dirname(feeds_path)
        self.library = books.Library(os.path.join(here, "books.toml"),
                                     os.environ.get("BOOKS_DB") or os.path.join(here, "books.db"))

    def fetch_feed(self, url):
        return self.feed_cache.get(url, lambda: reader.parse(self.raw_fetch(url)))

    def picture_fetch(self, url):
        if url.startswith("book:"):         # a book's cover or picture: from its EPUB (books.py)
            _b, bid, which = url.split(":", 2)
            return self.library.image(int(bid), which)

        def get():
            data = self.raw_fetch(picture.smaller(url))
            if len(data) > picture.MAX_SOURCE:
                raise ValueError("picture too big")
            return data
        return self.pictures.get(url, get)

    def picture_even(self, url):
        """its contrast evened out (picture.py): not a book's cover of our own"""
        if url.startswith("book:"):
            _b, bid, which = url.split(":", 2)
            return not self.library.prepared(int(bid), which)
        return True

    def name_picture(self, url):
        """a list names a picture: its id, and its image fetched meanwhile"""
        self.prefetch.submit(self._prefetch, url)
        return self.picture_names.name(url)

    def _prefetch(self, url):
        try:
            self.picture_fetch(url)
        except Exception as e:      # the app's request for it will say so
            log(f"picture prefetch failed ({why(e)})")

    def reader(self, what, one, s):
        pics = self.name_picture if one("pics") == "1" and picture.available() else None
        try:
            if what == "defaults":
                return reader.defaults_response(self.reader_defaults, self.feed_ids)
            if what == "find":
                return reader.find_response(self.fetch_feed, self.raw_fetch, self.feed_ids, one("url"))
            if what == "counts":
                return reader.counts_response(self.fetch_feed, self.feed_ids, one("f"), self.feed_pool.map)
            if what == "items":
                most = int(one("max", "0") or 0)
                return reader.items_response(self.fetch_feed, self.feed_ids, one("id"), s,
                                             max(1, min(reader.MAX_ITEMS, int(one("n", "20") or 20))),
                                             max(0, int(one("from", "0") or 0)), pics,
                                             max(500, most) if most else None, summaries=one("sum") != "0")
            if what == "post":
                return reader.post_response(self.fetch_feed, self.feed_ids, one("id"), one("key"), s,
                                            int(one("page", "1") or 1),
                                            max(500, min(8000, int(one("max", "2500") or 2500))), pics,
                                            cols=max(20, min(80, int(one("cols", "46") or 46))))
        except reader.NotAFeed:
            return record("ERR", "That feed can't be read") + "\n"
        except (OSError, http.client.HTTPException):
            return record("ERR", "The feed didn't answer, try later") + "\n"
        return record("ERR", "Unknown request") + "\n"

    def books(self, what, one):
        pics = self.name_picture if picture.available() else None
        w = max(100, min(books.MAX_W, int(one("w", "300") or 300)))
        lines = max(2, min(books.MAX_LINES, int(one("lines", "13") or 13)))
        books.use_font(one("font", "book"), one("lang", ""))
        bid = self.library.real(int(one("id", "0") or 0))        # (the app's number for it: books.app_id)
        if what == "list":
            ids = one("ids")
            return books.list_response(self.library, max(0, int(one("from", "0") or 0)),
                                       max(1, min(books.MAX_LIST, int(one("n", "20") or 20))),
                                       by_title=one("sort") == "title", author=int(one("author", "0") or 0),
                                       ids={self.library.real(int(i)) for i in ids.split(",") if i.isdigit()}
                                       if ids else None)
        if what == "authors":
            return books.authors_response(self.library)
        if what == "toc":
            return books.contents_response(self.library, bid, w, lines)
        if what == "marks":
            at = [int(a) for a in one("at", "").split(",") if a.isdigit()]
            return books.marks_response(self.library, bid, w, lines, at)
        if what == "info":
            return books.info_response(self.library, bid, w,
                                       min(lines, 8) if one("lines") else 4, pics)
        if what == "page":
            pos = one("pos")
            return books.page_response(self.library, bid, w, lines,
                                       page=int(one("p", "1") or 1), pos=int(pos) if pos else None,
                                       name_picture=pics)
        return record("ERR", "Unknown request") + "\n"

    def printout(self, one, s):
        """/v1/reader/printout's answer (printout.py), bytes"""
        try:
            return printout.printout_response(
                self.fetch_feed, self.feed_ids, one("id"), one("key"), s, max(0, int(one("page", "0") or 0)),
                max(500, min(8000, int(one("max", "2500") or 2500))), one("pics") == "1",
                max(20, min(80, int(one("cols", "46") or 46))), int(one("w", "80") or 80),
                int(one("h", "94") or 94), self.picture_fetch)
        except reader.NotAFeed:
            return (record("ERR", "That feed can't be read") + "\n").encode()
        except (OSError, http.client.HTTPException):
            return (record("ERR", "The feed didn't answer, try later") + "\n").encode()

    def packages(self, platform):
        """The programs for a platform (packages/<platform>/), None for one there are none for."""
        if not re.fullmatch(r"[a-z0-9]{1,16}", platform or ""):
            return None
        folder = os.path.join(self.packages_dir, platform)
        if not os.path.isdir(folder):
            return None
        if platform not in self.platforms:
            self.platforms[platform] = Packages(folder)
        return self.platforms[platform]

    def fetch(self, url, ttl=None):
        return self.cache.get(url, lambda: self.raw_fetch(url), ttl)

    def handle(self, path, query):
        """(status, content type, body bytes) for a GET."""
        # Latin-1: an app's GEOS-1 bytes (a place name it got from us) come through as they are (charset.decode)
        q = urllib.parse.parse_qs(query, encoding="latin-1")
        s = regional.settings(q)

        def one(name, default=""):
            v = q.get(name)
            return v[0] if v else default

        try:
            if path == "/v1/ping":
                return 200, "text/plain", b"OK|1\n"
            if path == "/v1/headlines":
                n = max(1, min(20, int(one("n", "15") or 15)))
                pics = self.name_picture if one("pics") == "1" and picture.available() else None
                most = int(one("max", "0") or 0)
                body = headlines.headlines_response(self.fetch, self.feeds, one("src"), s, n, picture=pics,
                                                    most=max(500, most) if most else None)
            elif path == "/v1/picture":
                body = picture.picture_response(self.picture_fetch, self.picture_names, one("id"),
                                                int(one("w", "288")), int(one("h", "190")),
                                                int(one("par", "1000")), int(one("max", "6000")),
                                                keep=self.pictures.get, size=int(one("bytes", "0")) or None,
                                                y=int(one("y")) if one("y") else None,
                                                rows=int(one("rows", "0")) or None, even=self.picture_even)
                return 200, "application/octet-stream", body
            elif path == "/v1/reader/printout":
                return 200, "application/octet-stream", self.printout(one, s)
            elif path.startswith("/v1/books/"):
                body = self.books(path[len("/v1/books/"):], one)
            elif path.startswith("/v1/reader/"):
                body = self.reader(path[len("/v1/reader/"):], one, s)
            elif path in ("/v1/scores", "/v1/game") and not self.scores_on:
                return 404, "text/plain", (record("ERR", "No scores on this server") + "\n").encode()
            elif path == "/v1/scores":
                body = scores.scores_response(self.fetch, self.leagues, one("league"), s)
            elif path == "/v1/game":
                body = scores.game_response(self.fetch, self.leagues, one("league"), one("id"), s)
            elif path == "/v1/geo":
                body = weather.geo_response(self.fetch, one("q"), s)
            elif path == "/v1/weather":
                lat, lon = float(one("lat")), float(one("lon"))
                if not (-90 <= lat <= 90 and -180 <= lon <= 180):
                    raise ValueError("lat/lon")
                # forecasts change slowly: rounded places share the cache
                days = one("days")
                body = weather.weather_response(self.fetch, round(lat, 2), round(lon, 2),
                                                place_name(one("name", "?"), s["lang"]), s,
                                                int(days) if days.isdigit() else None)
            elif path == "/v1/index" or path.startswith("/v1/pkg/"):
                pk = self.packages(one("platform", "atari"))
                if pk is None:
                    return 404, "text/plain", (record("ERR", "No programs for this computer") + "\n").encode()
                if path == "/v1/index":
                    return 200, "text/plain; charset=us-ascii", pk.index_response().encode("ascii", "replace")
                fn = pk.file(urllib.parse.unquote(path[len("/v1/pkg/"):]))
                if not fn:
                    return 404, "text/plain", (record("ERR", "No such package") + "\n").encode()
                with open(fn, "rb") as f:
                    return 200, "application/octet-stream", f.read()
            else:
                return 404, "text/plain", (record("ERR", "Unknown request") + "\n").encode()
        except ValueError:
            return 400, "text/plain", (record("ERR", "Bad request") + "\n").encode()
        except Exception as e:      # an upstream feed or API failed, with nothing recent enough cached
            log(f"{path}: upstream failed ({why(e)}), nothing cached to serve instead")
            return 502, "text/plain", (record("ERR", "The source didn't answer, try later") + "\n").encode()
        # ASCII, or GEOS-1's codes 128-255 (charset.py) when the app asked for them
        return 200, "text/plain; charset=iso-8859-1", body.encode("latin-1", "replace")


class Handler(http.server.BaseHTTPRequestHandler):
    service = None
    server_version = "geosnet/1.0"

    def do_GET(self):
        url = urllib.parse.urlsplit(self.path)
        status, ctype, body = self.service.handle(url.path, url.query)
        self.send_response(status)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Connection", "close")
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, fmt, *args):
        # no client address, no query (places people look up)
        path = self.path.split("?")[0] if hasattr(self, "path") else "-"
        print(f"{self.log_date_time_string()} {getattr(self, 'command', '-')} {path} "
              f"{args[1] if len(args) > 1 else ''}", flush=True)


def serve(host, port, feeds_path, packages_dir, scores_on=False):
    Handler.service = Service(feeds_path, packages_dir, scores_on=scores_on)
    httpd = http.server.ThreadingHTTPServer((host, port), Handler)
    httpd.daemon_threads = True
    print(f"geosnet on {host}:{port}, packages in {packages_dir}/<platform>"
          f"{', scores from ESPN' if scores_on else ', no scores'}", flush=True)
    httpd.serve_forever()


def default_paths():
    here = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    return os.path.join(here, "feeds.toml"), os.path.join(here, "packages")
