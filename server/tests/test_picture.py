"""The server's pictures (geosnet/picture.py) and the headlines' picture field. Needs Pillow (skipped without)."""

import io
import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from geosnet import app, headlines, picture, regional  # noqa: E402
import urllib.parse  # noqa: E402

try:
    from PIL import Image, ImageDraw
except ImportError:
    Image = None

FEED = b"""<?xml version="1.0" encoding="UTF-8"?>
<rss version="2.0" xmlns:media="http://search.yahoo.com/mrss/" xmlns:content="http://purl.org/rss/1.0/modules/content/">
<channel><title>Test</title>
<item><title>Media sizes</title><description>One</description>
  <media:content url="https://img.example/a-140.jpg" width="140" medium="image"/>
  <media:content url="https://img.example/a-460.jpg" width="460" medium="image"/>
  <media:content url="https://img.example/a-1200.jpg" width="1200" medium="image"/></item>
<item><title>Enclosure</title><description>Two</description>
  <enclosure url="https://img.example/b.jpg" type="image/jpeg" length="1"/></item>
<item><title>Img in text</title>
  <description>&lt;img src="https://s.w.org/images/core/emoji/1f600.png"&gt;
    &lt;img src="https://img.example/pixel.gif" width="1" height="1"&gt;
    &lt;p&gt;&lt;img src="https://img.example/c.png?x=1&amp;amp;y=2"&gt;Three&lt;/p&gt;</description></item>
<item><title>No picture</title><description>Four</description></item>
<item><title>Banner 1</title><description>&lt;img src="https://img.example/logo.png"&gt;</description></item>
<item><title>Banner 2</title><description>&lt;img src="https://img.example/logo.png"&gt;</description></item>
<item><title>Banner 3</title><description>&lt;img src="https://img.example/logo.png"&gt;</description></item>
<item><title>Video</title><description>Five</description>
  <media:content url="https://img.example/v.mp4" medium="video"/></item>
</channel></rss>"""

FEEDS = [{"id": "t", "name": "Test", "url": "https://feed.example/rss", "regions": ["us"], "lang": "en"}]


def uncompact(data, n):
    """GEOS's compacted bitmap back to n bytes"""
    out, i = bytearray(), 0
    while len(out) < n:
        c = data[i]
        if c < 128:
            out += bytes([data[i + 1]]) * c
            i += 2
        else:
            out += data[i + 1:i + 1 + c - 128]
            i += 1 + c - 128
    assert i == len(data), "data left over"
    return bytes(out)


def png(w, h, draw=None, mode="L", fill=128):
    im = Image.new(mode, (w, h), fill)
    if draw:
        draw(ImageDraw.Draw(im))
    b = io.BytesIO()
    im.save(b, "PNG")
    return b.getvalue()


class TestFeedPictures(unittest.TestCase):
    def test_pictures_in_feeds(self):
        pics = [i[3] for i in headlines.parse_feed(FEED)]
        self.assertEqual(pics[0], "https://img.example/a-460.jpg")     # the smallest at least 288 wide
        self.assertEqual(pics[1], "https://img.example/b.jpg")
        self.assertEqual(pics[2], "https://img.example/c.png?x=1&y=2")  # not the emoji or the tracker
        self.assertIsNone(pics[3])
        self.assertEqual(pics[4:7], [None] * 3)                         # one picture on 3 items: a banner
        self.assertIsNone(pics[7])                                      # a video isn't a picture

    def test_list_fits_the_room(self):
        s = regional.settings(urllib.parse.parse_qs("region=us&lang=en"))
        whole = headlines.headlines_response(lambda url: FEED, FEEDS, "t", s)
        cut = headlines.headlines_response(lambda url: FEED, FEEDS, "t", s, most=len(whole) - 1)
        self.assertLess(len(cut), len(whole) - 1)
        self.assertTrue(cut.endswith("\n"))
        self.assertEqual(cut.count("ITEM|"), whole.count("ITEM|") - 1)
        self.assertEqual(headlines.headlines_response(lambda url: FEED, FEEDS, "t", s, most=len(whole)), whole)

    def test_field_only_when_asked(self):
        s = regional.settings(urllib.parse.parse_qs("region=us&lang=en"))
        plain = headlines.headlines_response(lambda url: FEED, FEEDS, "t", s)
        self.assertTrue(all(len(l.split("|")) == 4 for l in plain.splitlines() if l.startswith("ITEM|")))
        named = []
        body = headlines.headlines_response(lambda url: FEED, FEEDS, "t", s,
                                            picture=lambda url: named.append(url) or f"p{len(named)}")
        items = [l.split("|") for l in body.splitlines() if l.startswith("ITEM|")]
        self.assertEqual([i[4] for i in items], ["p1", "p2", "p3", "", "", "", "", ""])


@unittest.skipIf(Image is None, "no Pillow")
class TestPicture(unittest.TestCase):
    def test_size_keeps_proportions(self):
        self.assertEqual(picture.size_for(1600, 900, 288, 140), (248, 140))      # 16:9, as high as allowed
        self.assertEqual(picture.size_for(1600, 400, 288, 140), (288, 72))       # wide: as wide as allowed
        # an NTSC Atari's pixels are 6/7 as wide as high: fewer lines for the same shape
        w, h = picture.size_for(1600, 400, 288, 140, par=857)
        self.assertEqual(w, 288)
        self.assertAlmostEqual(h, 288 / 4 * 0.857, delta=1)
        w, h = picture.size_for(300, 900, 288, 140)                              # tall: narrow, never stretched
        self.assertEqual(w % 8, 0)
        self.assertLessEqual(h, 140)
        self.assertEqual(h, round(w * 3))                                        # whole cards: 40 wide, 120 high

    def test_size_fits_the_memory(self):
        w, h = picture.size_for(1600, 900, 288, 190, par=857, most_bytes=4800)
        self.assertLessEqual(w // 8 * h, 4800)
        self.assertEqual(w, 280)                                                 # 16:9 on NTSC: 280 x 135
        self.assertAlmostEqual(h, w * 9 / 16 * 0.857, delta=1)

    def test_smaller_copies(self):
        npr = ("https://npr.brightspotcdn.com/dims3/default/strip/false/crop/8640x5760+0+0/resize/8640x5760!"
               "/quality/85/format/webp/?url=https%3A%2F%2Fexample")
        self.assertEqual(picture.smaller(npr), npr.replace("/resize/8640x5760!/", "/resize/640x/"))
        self.assertEqual(picture.smaller("https://img.example/a.jpg"), "https://img.example/a.jpg")

    def test_tiny_is_no_picture(self):
        names = picture.Names()
        pid = names.name("https://img.example/pixel.png")
        self.assertEqual(picture.picture_response(lambda url: png(1, 1), names, pid, 288, 190, 857, 6000),
                         b"ERR|No picture for this story\n")

    def test_compact(self):
        for data in (b"", b"\x00" * 300, bytes(range(256)) * 3, b"\x01\x01\x02\x02\x02\xff" * 50):
            self.assertEqual(uncompact(picture.compact(data), len(data)), data)

    def test_render(self):
        # black on the left half, white on the right
        src = png(400, 200, lambda d: d.rectangle((0, 0, 199, 199), fill=0), fill=255)
        cards, h, data = picture.render(src, 288, 140)
        raw = uncompact(data, cards * h)
        self.assertEqual(cards, 280 // 8)        # 400x200 in 288x140: 280x140
        self.assertEqual(h, 140)
        row = raw[70 * cards:71 * cards]
        self.assertEqual(row[0], 0xff)           # GEOS: a set bit is black
        self.assertEqual(row[-1], 0x00)

    def test_grey_is_dithered(self):
        cards, h, data = picture.render(png(320, 160, fill=128), 288, 140)
        raw = uncompact(data, cards * h)
        black = sum(bin(b).count("1") for b in raw) / (len(raw) * 8)
        self.assertTrue(0.3 < black < 0.7, black)

    def test_response(self):
        names = picture.Names()
        pid = names.name("https://img.example/a.png")
        src = png(320, 180, lambda d: d.ellipse((40, 20, 280, 160), fill=0), fill=255)
        body = picture.picture_response(lambda url: src, names, pid, 288, 140, 857, 6000)
        head, data = body.split(b"\n", 1)
        f = head.split(b"|")
        self.assertEqual(f[0], b"PIC")
        cards, h, n = int(f[1]), int(f[2]), int(f[3])
        self.assertEqual(len(data), n)
        self.assertEqual(len(uncompact(data, cards * h)), cards * h)
        self.assertLessEqual(cards * 8, 288)
        self.assertLessEqual(h, 140)
        # not enough room: how much it needs
        big = picture.picture_response(lambda url: src, names, pid, 288, 140, 857, 100)
        self.assertEqual(big, f"BIG|{len(body)}\n".encode())
        self.assertTrue(picture.picture_response(lambda url: src, names, "nope", 288, 140, 857, 6000)
                        .startswith(b"ERR|"))
        self.assertTrue(picture.picture_response(lambda url: b"not an image", names, pid, 288, 140, 857, 6000)
                        .startswith(b"ERR|"))

    def test_shown_as_it_is(self):
        """even=False: no contrast step (a dark picture stays dark)"""
        def dusk(d):                            # a dark gradient: many greys, so not a flat drawing
            for x in range(160):
                d.line((x, 0, x, 120), fill=10 + x // 2)
        src = png(160, 120, dusk)
        dark = sum(1 for r in picture.dithered(src, 160, 120, even=False)[2] for v in r if v == 0)
        evened = sum(1 for r in picture.dithered(src, 160, 120)[2] for v in r if v == 0)
        self.assertGreater(dark, evened)

    def test_pieces(self):
        """a tall picture (a cover: 2 x 3) a piece at a time: the pieces are its rows, in order"""
        names = picture.Names()
        pid = names.name("https://img.example/tall.png")
        src = png(200, 300, lambda d: d.ellipse((10, 10, 190, 290), fill=0), fill=255)
        whole = picture.bitmap(src, 304, 1200, 857)
        cards, ph = whole[0], whole[1]
        self.assertEqual(cards, 38)
        self.assertAlmostEqual(ph, 304 * 1.5 * 0.857, delta=2)          # taller than the screen
        got, y = b"", 0
        while y < ph:
            body = picture.picture_response(lambda url: src, names, pid, 304, 1200, 857, 1500, y=y, rows=170)
            head, data = body.split(b"\n", 1)
            f = head.split(b"|")
            self.assertEqual((f[0], int(f[1]), int(f[4])), (b"PIC", cards, ph))
            n = int(f[2])
            self.assertTrue(1 <= n <= 170 and len(body) <= 1500)
            got += uncompact(data, cards * n)
            y += n
        self.assertEqual(got, whole[2])
        # past the end: the last row; too little room for even a row: how much
        last = picture.picture_response(lambda url: src, names, pid, 304, 1200, 857, 1500, y=9999, rows=170)
        self.assertEqual(last.split(b"|")[2], b"1")
        self.assertTrue(picture.picture_response(lambda url: src, names, pid, 304, 1200, 857, 10, y=0, rows=8)
                        .startswith(b"BIG|"))


@unittest.skipIf(Image is None, "no Pillow")
class TestService(unittest.TestCase):
    def setUp(self):
        here = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
        self.src = png(300, 200, lambda d: d.rectangle((50, 50, 250, 150), fill=0), fill=255)
        self.fetched = []

        def fetch(url):
            self.fetched.append(url)
            return self.src if url.startswith("https://img.example/") else FEED
        self.svc = app.Service(os.path.join(here, "feeds.toml"), os.path.join(here, "packages"), fetch=fetch)
        self.svc.feeds = FEEDS

    def tearDown(self):
        self.svc.prefetch.shutdown(wait=True)

    def test_list_then_picture(self):
        st, _, body = self.svc.handle("/v1/headlines", "region=us&src=t&pics=1")
        self.assertEqual(st, 200)
        pid = body.decode().splitlines()[3].split("|")[4]
        self.svc.prefetch.shutdown(wait=True)        # the list's pictures fetched meanwhile
        self.assertIn("https://img.example/a-460.jpg", self.fetched)
        st, ctype, pic = self.svc.handle("/v1/picture", f"id={pid}&w=288&h=140&par=857&max=7000")
        self.assertEqual((st, ctype), (200, "application/octet-stream"))
        self.assertTrue(pic.startswith(b"PIC|"))
        self.assertEqual(self.fetched.count("https://img.example/a-460.jpg"), 1)     # from the cache
        self.assertEqual(self.svc.handle("/v1/picture", "id=x&w=a")[0], 400)

    def test_no_field_without_pics(self):
        body = self.svc.handle("/v1/headlines", "region=us&src=t")[2].decode()
        self.assertEqual(len(body.splitlines()[3].split("|")), 4)


if __name__ == "__main__":
    unittest.main()
