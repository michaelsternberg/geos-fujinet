"""printout.py: a Reader post drawn for a GEOS printer driver's PrintBuffer"""

import io
import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from geosnet import printout, reader  # noqa: E402
from test_reader import BLOG, NOW, US, fetcher  # noqa: E402


def png(w, h):
    from PIL import Image
    im = Image.new("L", (w, h), 255)
    for x in range(w // 4, w * 3 // 4):
        for y in range(h // 4, h * 3 // 4):
            im.putpixel((x, y), 0)
    out = io.BytesIO()
    im.save(out, "PNG")
    return out.getvalue()


def sheets(body, w=80, h=94):
    """the answer's sheets as card rows (lists of 640 bytes)"""
    head, _, data = body.partition(b"\n")
    n = int(head.split(b"|")[1])
    out, pos = [], 0
    for _ in range(n):
        rows = []
        for _ in range(h):
            row, used = printout.unpackbits(data[pos:], w * 8)
            rows.append(row)
            pos += used
        out.append(rows)
    assert pos == len(data), "bytes after the last sheet"
    return out


class PackBits(unittest.TestCase):
    def test_round_trip(self):
        for data in [bytes(640), bytes(range(256)) * 3, b"\x01\x02" * 300 + b"\xff" * 200, b"\x05", b""]:
            packed = printout.packbits(data)
            self.assertEqual(printout.unpackbits(packed, len(data)), (data, len(packed)))
        self.assertEqual(len(printout.packbits(bytes(640))), 10)        # a blank row: 5 runs of 128


@unittest.skipUnless(printout.available(), "needs Pillow and DejaVu's fonts")
class Printout(unittest.TestCase):
    def setUp(self):
        self.reg = reader.Registry()
        self.pages = {"https://blog.example/feed/": BLOG, "https://blog.example/a.jpg": png(300, 200)}
        self.fetch = fetcher(self.pages)
        self.feed = lambda url: reader.parse(self.fetch(url))
        self.fid = self.reg.add("https://blog.example/feed/")
        self.key = reader.item_key("post-3")

    def response(self, page=0, w=80, h=94):
        return printout.printout_response(self.feed, self.reg, self.fid, self.key, US, page, 2000, True, 46, w, h,
                                          self.fetch, NOW)

    def test_sheet(self):
        body = self.response()
        self.assertTrue(body.startswith(b"PRINT|1\n"))
        sheet = sheets(body)[0]
        self.assertEqual(len(sheet), 94)
        inked = [r for r, row in enumerate(sheet) if any(row)]
        self.assertGreater(len(inked), 10)
        self.assertEqual(sheet[0], bytes(640))              # the top margin
        self.assertEqual(sheet[-1], bytes(640))             # the bottom's
        # the margins left and right: cards 0-4 and 75-79 blank
        self.assertFalse(any(any(row[:40]) or any(row[600:]) for row in sheet))
        # the picture: a block of black (its middle) somewhere, 8 dots of a card all set
        self.assertTrue(any(row[c * 8:c * 8 + 8] == b"\xff" * 8 for row in sheet for c in range(80)))

    def test_pages_and_errors(self):
        self.assertEqual(self.response(page=1)[:8], b"PRINT|1\n")
        small = sheets(self.response(h=30), h=30)          # a short sheet: more of them
        self.assertGreater(len(small), 1)
        self.assertEqual(printout.printout_response(self.feed, self.reg, self.fid, "ffffff", US, 0, 2000, True,
                                                    46, 80, 94, self.fetch, NOW),
                         b"ERR|That post is no longer in the feed\n")
        self.assertEqual(printout.printout_response(self.feed, self.reg, "deadbeef", self.key, US, 0, 2000, True,
                                                    46, 80, 94, self.fetch, NOW), b"UNKNOWN|deadbeef\n")

    def test_missing_picture(self):
        del self.pages["https://blog.example/a.jpg"]
        self.assertTrue(self.response().startswith(b"PRINT|1\n"))      # left out


if __name__ == "__main__":
    unittest.main()
