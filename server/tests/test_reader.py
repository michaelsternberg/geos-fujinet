"""The FujiNet Reader's feeds (geosnet/reader.py) and the server's public-only fetching (app.py). No network."""

import datetime
import http.server
import os
import sys
import threading
import unittest

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from geosnet import app, reader, regional  # noqa: E402

BLOG = """<?xml version="1.0" encoding="UTF-8"?>
<rss version="2.0" xmlns:content="http://purl.org/rss/1.0/modules/content/">
<channel><title>A Blog &amp; More</title><language>es-419</language>
<image><title>Not the name</title><url>https://blog.example/logo.png</url></image>
<item><title>Newest</title><guid>post-3</guid><link>https://blog.example/3</link>
  <pubDate>Tue, 08 Dec 2026 13:21:00 +0000</pubDate>
  <description>Short summary three.</description>
  <content:encoded><![CDATA[<h2>Intro</h2><p>First paragraph, with <b>bold</b> and a
    <a href="x">link</a>.</p><script>alert(1)</script>
    <p><img src="https://blog.example/a.jpg" width="600"><img src="https://s.w.org/images/core/emoji/1f600.png">
    <img src="https://blog.example/t.gif" width="1" height="1"></p>
    <ul><li>one</li><li>two</li></ul><p>Last &amp; final.</p>
    <p><img src="https://blog.example/a.jpg"></p>]]></content:encoded></item>
<item><title>Middle</title><guid>post-2</guid><pubDate>Mon, 07 Dec 2026 10:00:00 +0000</pubDate>
  <description><![CDATA[<p>Only a description, <i>as HTML</i>.</p>]]></description></item>
<item><title>Oldest</title><guid>post-1</guid><pubDate>Fri, 22 Apr 2016 09:00:00 +0000</pubDate>
  <description>Old.</description></item>
</channel></rss>""".encode()

ATOM = b"""<?xml version="1.0" encoding="utf-8"?>
<feed xmlns="http://www.w3.org/2005/Atom" xml:lang="de"><title>Atom Blog</title>
<entry><title>Eintrag</title><id>tag:x,1</id><updated>2026-12-01T10:00:00Z</updated>
  <link href="https://atom.example/1"/><summary>Kurz.</summary>
  <content type="xhtml"><div xmlns="http://www.w3.org/1999/xhtml"><p>Lang und ausf\xc3\xbchrlich.</p></div></content>
</entry></feed>"""

PODCAST = b"""<?xml version="1.0"?><rss version="2.0"><channel><title>Pod</title>""" + b"".join(
    b"<item><title>Episode %d</title><guid>ep%d</guid><description>Notes %d</description>"
    b"<enclosure url='https://pod.example/%d.mp3' type='audio/mpeg' length='1'/></item>" % (i, i, i, i)
    for i in range(100, 0, -1)) + b"</channel></rss>"

PAGE = b"""<!doctype html><html lang="es-419"><head>
<link rel="alternate" type="application/rss+xml" title="Blog - Comments Feed" href="/comments/feed/">
<link rel="alternate" type="application/rss+xml" title="Blog" href="/feed/">
</head><body>Hello</body></html>"""

NOW = datetime.datetime(2026, 12, 8, 18, 0, tzinfo=datetime.timezone.utc)
US = regional.settings({"region": ["us"]})


def fetcher(pages):
    calls = []

    def fetch(url):
        calls.append(url)
        if url not in pages:
            raise OSError("no such page")
        return pages[url]
    fetch.calls = calls
    return fetch


class Parse(unittest.TestCase):
    def test_rss(self):
        f = reader.parse(BLOG)
        self.assertEqual(f["name"], "A Blog & More")
        self.assertEqual(f["lang"], "es")
        self.assertEqual([i["title"] for i in f["items"]], ["Newest", "Middle", "Oldest"])
        self.assertEqual(f["items"][0]["key"], reader.item_key("post-3"))
        self.assertIn("First paragraph", f["items"][0]["body"])
        self.assertEqual(f["items"][0]["summary"], "Short summary three.")
        self.assertEqual(f["items"][1]["body"], f["items"][1]["summary"])     # no content: the description
        self.assertEqual(f["items"][0]["picture"], "https://blog.example/a.jpg")

    def test_atom(self):
        f = reader.parse(ATOM)
        self.assertEqual((f["name"], f["lang"]), ("Atom Blog", "de"))
        self.assertIn("ausführlich", f["items"][0]["body"])
        self.assertEqual(f["items"][0]["link"], "https://atom.example/1")

    def test_long_feed_kept_short(self):
        f = reader.parse(PODCAST)
        self.assertEqual(len(f["items"]), reader.MAX_ITEMS)
        self.assertEqual(f["items"][0]["title"], "Episode 100")
        self.assertIsNone(f["items"][0]["picture"])         # audio isn't a picture

    def test_not_a_feed(self):
        for data in (PAGE, b"not xml at all", b"<html><body/></html>"):
            with self.assertRaises(reader.NotAFeed):
                reader.parse(data)


class Paragraphs(unittest.TestCase):
    def test_paragraphs(self):
        body = reader.parse(BLOG)["items"][0]["body"]
        self.assertEqual(reader.paragraphs(body), [
            ("H", "Intro"), ("T", "First paragraph, with bold and a link."),
            ("P", "https://blog.example/a.jpg"),
            ("T", "- one"), ("T", "- two"), ("T", "Last & final.")])

    def test_code_block(self):
        body = ("<p>Before.</p><pre>2CA4  4B10 F666  LCB  1,0,-2458\n\tLDA #$01 ; a|b\n\n"
                "<b>2CBC</b>  5901       PZW  0,1\n</pre><p>After.</p>")
        paras = reader.paragraphs(body)
        self.assertEqual([k for k, _ in paras], ["T", "C", "T"])
        self.assertEqual(reader.code_lines(paras[1][1], 46), [
            "2CA4  4B10 F666  LCB  1,0,-2458", "        LDA #$01 ; a|b", "", "2CBC  5901       PZW  0,1"])

    def test_long_code_line_broken(self):
        lines = reader.code_lines("x" * 100, 46)
        self.assertEqual([len(l) for l in lines], [46, 46, 10])
        self.assertTrue(lines[0].endswith("\\") and lines[1].endswith("\\"))
        self.assertEqual("".join(l.rstrip("\\") for l in lines), "x" * 100)

    def test_code_broken_at_a_space(self):
        line = "#1258 1 -> expConv         initialize exponent converter"
        self.assertEqual(reader.code_lines(line, 46), ["#1258 1 -> expConv         initialize\\",
                                                       "exponent converter"])

    def test_podcast_audio(self):
        rss = (b'<rss xmlns:itunes="http://www.itunes.com/dtds/podcast-1.0.dtd"><channel><title>ANTIC</title>'
               b'<item><title>Ep 1</title><description>Notes.</description>'
               b'<enclosure url="https://x.example/ep1.mp3?a=1" length="66123456" type="audio/mpeg"/>'
               b'<itunes:duration>4325</itunes:duration></item>'
               b'<item><title>Ep 0</title><description>Old.</description>'
               b'<enclosure url="https://x.example/ep0.m4a" type="audio/x-m4a"/>'
               b'<itunes:duration>05:07</itunes:duration></item>'
               b'<item><title>Text</title><description>No audio.</description></item></channel></rss>')
        items = reader.parse(rss)["items"]
        self.assertEqual([i["audio"] for i in items], ["1:12:05, 66 MB (MP3)", "5:07 (M4A)", ""])

    def test_tables(self):
        grid = reader.paragraphs("<table><tr><th>Op</th><th>Cycles</th></tr><tr><td>LDA</td><td>2</td></tr>"
                                 "<tr><td>JSR</td><td>6</td></tr></table>")
        self.assertEqual(reader.table_lines(*grid[0][1], 46), [
            ("C", "Op   Cycles"), ("C", "---  ------"), ("C", "LDA  2"), ("C", "JSR  6")])
        powers = reader.paragraphs("<table><tr><th>i</th><th>log 1+2<sup>-i</sup></th></tr>"
                                   "<tr><td>2</td><td>0.32</td></tr></table>")
        self.assertEqual(powers[0][1][0][0], ["i", "log 1+2^-i"])
        wide = reader.table_lines([["Chip", "What it does"], ["8087", "x" * 50]], True, 46)
        self.assertEqual(wide, [("T", "Chip: 8087; What it does: " + "x" * 50)])
        # Blogger's picture and caption: a picture, then its text
        layout = reader.paragraphs('<table class="tr-caption-container"><tr><td><img src="https://x.example/d.jpg">'
                                   '</td></tr><tr><td class="tr-caption">The die.</td></tr></table>')
        self.assertEqual(layout, [("P", "https://x.example/d.jpg"), ("T", "The die.")])

    def test_powers(self):
        self.assertEqual(reader.paragraphs("<p>1+2<sup>-1</sup>, x<sup>n+1</sup> and 10<sup>3</sup>.</p>"),
                         [("T", "1+2^-1, x^(n+1) and 10^3.")])

    def test_split(self):
        text = "One sentence here. " * 30
        parts = reader._split(text.strip(), 100)
        self.assertTrue(all(len(p) <= 100 for p in parts))
        self.assertEqual(" ".join(parts), text.strip())
        self.assertTrue(parts[0].endswith("."))


class Requests(unittest.TestCase):
    def setUp(self):
        self.reg = reader.Registry()
        self.pages = {"https://blog.example/feed/": BLOG, "https://blog.example/": PAGE,
                      "https://pod.example/rss": PODCAST, "https://atom.example/atom.xml": ATOM,
                      "https://atom.example/": b"<html><body>no links</body></html>"}
        self.fetch = fetcher(self.pages)
        self.feed = lambda url: reader.parse(self.fetch(url))

    def test_find(self):
        # a site: its page's feed link (not its comments' feed), its language from the feed
        out = reader.find_response(self.feed, self.fetch, self.reg, "blog.example/")
        fid = reader.feed_id("https://blog.example/feed/")
        self.assertEqual(out, f"FEED|{fid}|A Blog & More|https://blog.example/feed/|es\n")
        self.assertEqual(self.reg.url(fid), "https://blog.example/feed/")
        # a feed itself
        out = reader.find_response(self.feed, self.fetch, self.reg, "https://pod.example/rss")
        self.assertTrue(out.startswith(f"FEED|{reader.feed_id('https://pod.example/rss')}|Pod|"))
        # no link: the usual places
        out = reader.find_response(self.feed, self.fetch, self.reg, "https://atom.example/")
        self.assertIn("|https://atom.example/atom.xml|de", out)
        # one feed offered as RSS and Atom (Blogger): once
        self.pages["https://two.example/"] = PAGE.replace(b"/comments/feed/", b"/feed/?alt=atom")
        self.pages["https://two.example/feed/"] = self.pages["https://two.example/feed/?alt=atom"] = BLOG
        self.assertEqual(len(reader.find_response(self.feed, self.fetch, self.reg, "two.example").splitlines()), 1)
        self.assertEqual(reader.find_response(self.feed, self.fetch, self.reg, "https://nothing.example/"),
                         "ERR|Can't reach that address\n")
        self.assertEqual(reader.find_response(self.feed, self.fetch, self.reg, "ftp://x/"),
                         "ERR|That isn't a web address\n")

    def test_counts(self):
        blog = self.reg.add("https://blog.example/feed/")
        pod = self.reg.add("https://pod.example/rss")
        gone = self.reg.add("https://gone.example/rss")
        k2 = reader.item_key("post-2")
        out = reader.counts_response(self.feed, self.reg, f"{blog}.{k2},{pod}.,{pod}.abcdef,{gone}.,12345678.")
        k3, ep = reader.item_key("post-3"), reader.item_key("ep100")
        self.assertEqual(out.splitlines(), [f"COUNT|{blog}|1||{k3}", f"COUNT|{pod}|30||{ep}",
                                            f"COUNT|{pod}|30|+|{ep}", f"COUNT|{gone}|0|!|", "UNKNOWN|12345678"])

    def test_items(self):
        fid = self.reg.add("https://blog.example/feed/")
        lines = reader.items_response(self.feed, self.reg, fid, US, now=NOW,
                                      picture=lambda u: "p" + u[-5:]).splitlines()
        self.assertEqual(lines[0], f"FEED|{fid}|A Blog & More|3|es")
        f = lines[1].split("|")
        self.assertEqual(f[1:6], [reader.item_key("post-3"), "Newest", "1:21 PM", "Short summary three.", "pa.jpg"])
        self.assertGreater(int(f[6]), 40)
        self.assertEqual(lines[2].split("|")[3], "12/7")
        self.assertEqual(lines[3].split("|")[3], "4/22/16")
        more = reader.items_response(self.feed, self.reg, fid, US, n=1, start=1, now=NOW).splitlines()
        self.assertEqual([l.split("|")[2] for l in more[1:]], ["Middle"])
        bare = reader.items_response(self.feed, self.reg, fid, US, now=NOW, summaries=False).splitlines()
        self.assertEqual([l.split("|")[4] for l in bare[1:]], ["", "", ""])
        short = reader.items_response(self.feed, self.reg, fid, US, now=NOW, most=150)
        self.assertLessEqual(len(short), 150)
        self.assertEqual(reader.items_response(self.feed, self.reg, "deadbeef", US), "UNKNOWN|deadbeef\n")

    def test_post_pages(self):
        long_post = BLOG.replace(b"<p>Last &amp; final.</p>",
                                 b"".join(b"<p>Paragraph %d. " % i + b"Words go on and on. " * 12 + b"</p>"
                                          for i in range(20)))
        self.pages["https://blog.example/feed/"] = long_post
        fid = self.reg.add("https://blog.example/feed/")
        key = reader.item_key("post-3")
        named = []

        def name(url):
            named.append(url)
            return "0123456789"
        first = reader.post_response(self.feed, self.reg, fid, key, US, 1, 1000, name, NOW).splitlines()
        head = first[0].split("|")
        self.assertEqual(head[0:2], ["POST", "1"])
        pages = int(head[2])
        self.assertGreater(pages, 3)
        self.assertEqual(head[3:], ["Newest", "1:21 PM"])
        self.assertEqual(first[1:4], ["H|Intro", "T|First paragraph, with bold and a link.", "P|0123456789"])
        self.assertEqual(named, ["https://blog.example/a.jpg"])
        text = []
        for page in range(1, pages + 1):
            out = reader.post_response(self.feed, self.reg, fid, key, US, page, 1000, name, NOW)
            self.assertLessEqual(len(out), 1000)
            text += out.splitlines()[1:]
        self.assertEqual(sum(1 for t in text if t.startswith("T|Paragraph")), 20)
        self.assertEqual(named, ["https://blog.example/a.jpg"] * 2)         # only page 1 has it
        no_pics = reader.post_response(self.feed, self.reg, fid, key, US, 1, 1000, None, NOW)
        self.assertNotIn("P|", no_pics)
        self.assertEqual(reader.post_response(self.feed, self.reg, fid, "ffffff", US),
                         "ERR|That post is no longer in the feed\n")

    def test_defaults(self):
        out = reader.defaults_response([{"name": "Atariteca", "url": "https://a.example/f", "lang": "es"}],
                                       self.reg)
        fid = reader.feed_id("https://a.example/f")
        self.assertEqual(out, f"FEED|{fid}|Atariteca|https://a.example/f|es\n")
        self.assertEqual(self.reg.url(fid), "https://a.example/f")


class Service(unittest.TestCase):
    def test_routes(self):
        here = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
        fetch = fetcher({"https://blog.example/": PAGE, "https://blog.example/feed/": BLOG})
        svc = app.Service(os.path.join(here, "feeds.toml"), os.path.join(here, "packages"), fetch=fetch)
        status, _, body = svc.handle("/v1/reader/defaults", "")
        self.assertEqual(status, 200)
        self.assertIn(b"|Atari Projects|https://atariprojects.org/feed/|en", body)
        body = svc.handle("/v1/reader/find", "url=blog.example")[2].decode()
        fid = body.split("|")[1]
        body = svc.handle("/v1/reader/items", f"id={fid}&region=us")[2].decode()
        self.assertIn("|Newest|", body)
        n = len(fetch.calls)
        svc.handle("/v1/reader/counts", f"f={fid}.")
        self.assertEqual(len(fetch.calls), n)       # cached
        body = svc.handle("/v1/reader/post", f"id={fid}&key={reader.item_key('post-3')}")[2].decode()
        self.assertTrue(body.startswith("POST|1|1|Newest|"))
        self.assertEqual(svc.handle("/v1/reader/nope", "")[2], b"ERR|Unknown request\n")
        svc.prefetch.shutdown(wait=False)
        svc.feed_pool.shutdown(wait=False)


class PublicOnly(unittest.TestCase):
    def test_private_addresses_refused(self):
        for host in ("127.0.0.1", "10.0.0.5", "192.168.1.233", "169.254.169.254", "::1", "100.64.0.1",
                     "localhost"):
            with self.assertRaises(app.NotPublic, msg=host):
                app._public(host, 80)

    def test_fetch_refuses_this_machine(self):
        class H(http.server.BaseHTTPRequestHandler):
            def do_GET(self):
                self.send_response(200)
                self.end_headers()
                self.wfile.write(b"secret")

            def log_message(self, *a):
                pass
        srv = http.server.HTTPServer(("127.0.0.1", 0), H)
        threading.Thread(target=srv.serve_forever, daemon=True).start()
        try:
            with self.assertRaises(OSError):
                app.web_fetch(f"http://127.0.0.1:{srv.server_port}/")
            for url in ("file:///etc/passwd", "ftp://127.0.0.1/"):
                with self.assertRaises(Exception, msg=url):
                    app.web_fetch(url)
        finally:
            srv.shutdown()


if __name__ == "__main__":
    unittest.main()
