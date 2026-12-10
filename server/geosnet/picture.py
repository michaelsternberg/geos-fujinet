"""Pictures for the apps: a feed item's image, scaled, its contrast evened out and dithered to GEOS's black and white.

    GET /v1/picture?id=<id>&w=288&h=190&bytes=4800&par=857&max=5000

id: a picture the server has named in a list it sent (headlines.py's ITEM records, a future reader's), never a URL
from the app: the server only fetches images its own feeds link to. w, h: the most pixels the app has room for (at
most 320 x 200), bytes: the most memory the picture may take (its size is the largest that fits all three); par: the app's pixel aspect (width / height x 1000: an NTSC Atari's 857, a PAL Atari's 1040, a
C64's 936; 1000 for square), so that the picture keeps its proportions on that screen; max: the bytes the app can take.

    PIC|<cards>|<height>|<bytes>\\n  then the bitmap in GEOS's compacted form (BitmapUp's), <bytes> long

    GET /v1/picture?id=<id>&w=304&h=1200&par=857&max=5000&y=<row>&rows=<n>

A picture taller than the screen, a piece at a time (FujiNet Books' viewer: a cover or a book's picture, as wide as
the screen and panned up and down): made once at its whole height (h up to MAX_TALL, no bytes limit) and kept, then
its rows from y, n of them or as many as fit max:
    PIC|<cards>|<rows>|<bytes>|<height>\\n  then those rows compacted; height: the whole picture's
    BIG|<bytes>\\n                    it would take <bytes> (more than max): ask again with more room
    ERR|<message>\\n

The picture is scaled by the same factor across and down (after the pixel aspect), never cropped: as wide as w,
less when h or bytes would be passed. It's turned grey, its contrast evened out (half the image, half its histogram
equalised: dark and flat photos come out readable, without equalising's harshness), sharpened a little and dithered
with Bill Atkinson's dither. A picture of a few flat colours (a logo, a diagram, a screenshot) skips the contrast step,
and so does one drawn to be shown as it is (FujiNet Books' covers of our own: picture_response's even).

Needs Pillow; without it there are no pictures (available() is False and the lists name none).
"""

import hashlib
import io
import re
import threading
import warnings

try:
    from PIL import Image, ImageFilter, ImageOps
    # a JPEG decodes at an eighth of its size or less (draft), so a big photo is cheap; anything else over
    # MAX_PIXELS is refused before it's decoded (a 50-megapixel PNG would take 150MB)
    Image.MAX_IMAGE_PIXELS = 100_000_000
    warnings.simplefilter("ignore", Image.DecompressionBombWarning)
except ImportError:         # pragma: no cover - the server runs without pictures
    Image = None

MAX_W, MAX_H = 320, 200
MAX_TALL = 1200                     # the most rows of a picture sent a piece at a time
MAX_SOURCE = 8 * 1024 * 1024        # the most bytes of an image fetched
MAX_PIXELS = 16_000_000             # the most pixels of an image that isn't a JPEG
MIN_SIDE = 32                       # an image narrower or lower is a tracker or an icon, not a picture

# image services that make a picture any size asked for, and feeds that link the biggest: asked for 640 wide.
# Brightspot's (NPR: /dims3/.../resize/8640x5760!/..., full-size WebP of 25-50 megapixels)
SMALLER = [(re.compile(r"(/dims\d/.*?/resize/)\d+x\d+!?/"), r"\g<1>640x/")]


class NoPicture(ValueError):
    """the image isn't a picture worth showing"""


def smaller(url):
    """the URL of a smaller copy of the image, where its server makes one (SMALLER)"""
    for pattern, repl in SMALLER:
        url = pattern.sub(repl, url, count=1)
    return url


def available():
    return Image is not None


class Names:
    """Picture ids for image URLs: 10 hex digits of the URL's hash, kept for the URLs of lists sent lately."""

    def __init__(self, size=4000):
        self.size = size
        self.urls = {}
        self.lock = threading.Lock()

    def name(self, url):
        pid = hashlib.sha1(url.encode("utf-8", "replace")).hexdigest()[:10]
        with self.lock:
            if pid not in self.urls and len(self.urls) >= self.size:
                for k in list(self.urls)[:self.size // 4]:      # the oldest quarter
                    del self.urls[k]
            self.urls[pid] = url
        return pid

    def url(self, pid):
        with self.lock:
            return self.urls.get(pid)


def flat(im):
    """a few grey levels hold most of the pixels: a drawing, a logo or a screenshot rather than a photo"""
    h = sorted(im.histogram(), reverse=True)
    return sum(h[:8]) > sum(h) // 2


def size_for(w, h, most_w, most_h, par=1000, most_bytes=None):
    """(width, height) in the screen's pixels: the image scaled the same both ways on a screen whose pixels are
    par/1000 as wide as high, as wide as most_w unless most_h or most_bytes (its bitmap's) is passed first; the
    width whole cards (8 pixels)"""
    shown_h = h * par / 1000             # the image's height in the screen's pixels at its width: a narrow pixel
                                         # (par < 1000) is the taller, so fewer of them make the same height
    k = min(most_w / w, most_h / shown_h)
    pw = max(8, int(w * k) // 8 * 8)
    while True:
        ph = max(1, min(most_h, round(shown_h * pw / w)))
        if not most_bytes or pw == 8 or pw // 8 * ph <= most_bytes:
            return pw, ph
        pw -= 8


def atkinson(img):
    """Bill Atkinson's dither: 6/8 of each pixel's error to 6 neighbours. img: Pillow L. Rows of 0 (black) / 1."""
    w, h = img.size
    px = list(img.getdata())
    rows = [[float(v) for v in px[y * w:(y + 1) * w]] + [0.0, 0.0] for y in range(h)]
    rows += [[0.0] * (w + 2) for _ in range(2)]
    out = []
    for y in range(h):
        cur, n1, n2 = rows[y], rows[y + 1], rows[y + 2]
        line = bytearray(w)
        for x in range(w):
            v = cur[x]
            bit = 1 if v >= 128 else 0
            e = (v - 255 * bit) / 8
            line[x] = bit
            cur[x + 1] += e
            cur[x + 2] += e
            n1[x - 1] += e
            n1[x] += e
            n1[x + 1] += e
            n2[x] += e
        out.append(line)
    return out


def compact(data):
    """GEOS's compacted bitmap (BitmapUp's): 1-127 n then a byte (n of it), 128+n then n bytes (n at most 91)."""
    out, i, lit = bytearray(), 0, bytearray()

    def flush():
        while lit:
            k = min(len(lit), 91)
            out.append(128 + k)
            out.extend(lit[:k])
            del lit[:k]

    while i < len(data):
        j = i
        while j < len(data) and j - i < 127 and data[j] == data[i]:
            j += 1
        if j - i >= 3 or (j - i == 2 and not lit):
            flush()
            out += bytes([j - i, data[i]])
        else:
            lit.extend(data[i:j])
        i = j
    flush()
    return bytes(out)


def dithered(source, most_w, most_h, par=1000, most_bytes=None, grow=True, even=True):
    """image file bytes -> (width, height, rows of 0 (black) / 1): scaled (size_for), dithered; grow False: no
    bigger than the image (a pixel a dot, printout.py's)"""
    im = Image.open(io.BytesIO(source))
    if im.format == "JPEG":
        im.draft("L", (most_w * 2, most_h * 2))    # decoded at a smaller size: faster, less memory
    elif im.width * im.height > MAX_PIXELS:
        raise ValueError("picture too big")
    if im.width < MIN_SIDE or im.height < MIN_SIDE:
        raise NoPicture("too small")
    im = ImageOps.exif_transpose(im)
    if im.mode in ("RGBA", "LA", "P", "PA"):
        im = im.convert("RGBA")
        bg = Image.new("RGBA", im.size, (255, 255, 255, 255))
        im = Image.alpha_composite(bg, im)
    im = im.convert("L")
    if not grow:
        most_w, most_h = min(most_w, max(8, im.width)), min(most_h, im.height)
    pw, ph = size_for(im.width, im.height, most_w, most_h, par, most_bytes)
    im = im.resize((pw, ph), Image.LANCZOS)
    if even and not flat(im):
        im = Image.blend(im, ImageOps.equalize(im), 0.5)
    im = im.filter(ImageFilter.UnsharpMask(radius=1, percent=50, threshold=2))
    return pw, ph, atkinson(im)


def bitmap(source, most_w, most_h, par=1000, most_bytes=None, even=True):
    """image file bytes -> (cards, height, GEOS bitmap: a row's cards, row after row, a set bit black)"""
    pw, ph, rows = dithered(source, most_w, most_h, par, most_bytes, even=even)
    cards = pw // 8
    bits = bytearray()
    for line in rows:
        for c in range(cards):
            b = 0
            for k in range(8):
                b = b << 1 | (1 - line[c * 8 + k])         # GEOS: a set bit is black
            bits.append(b)
    return cards, ph, bytes(bits)


def render(source, most_w, most_h, par=1000, most_bytes=None, even=True):
    """image file bytes -> (cards, height, GEOS compacted bitmap)"""
    cards, ph, bits = bitmap(source, most_w, most_h, par, most_bytes, even)
    return cards, ph, compact(bits)


def piece(cards, ph, bits, y, rows, most):
    """the answer for rows from y (as many of n as fit most bytes, at least one) of a bitmap"""
    y = max(0, min(ph - 1, y))
    n = max(1, min(rows, ph - y))
    while True:
        data = compact(bits[y * cards:(y + n) * cards])
        head = f"PIC|{cards}|{n}|{len(data)}|{ph}\n".encode()
        if len(head) + len(data) <= most:
            return head + data
        if n == 1:
            return f"BIG|{len(head) + len(data)}\n".encode()
        n = max(1, n - 8 if n > 16 else n // 2)


def picture_response(fetch, names, pid, w, h, par, most, keep=lambda key, make: make(), size=None, y=None,
                     rows=None, even=lambda url: True):
    """the answer to /v1/picture (bytes); fetch(url) -> the image's bytes (cached); keep(key, make): a cache for
    the rendered pictures (the same picture for the next Atari, or the one asking again with more room); size:
    the most bytes its bitmap may take (bytes=), the compacted form's few more left for; y, rows: a piece of a
    tall one (piece()); even(url): False for a picture made to be shown as it is (no contrast step: a book's cover
    drawn for it)"""
    if not available():
        return b"ERR|No pictures on this server\n"
    url = names.url(pid)
    if not url:
        return b"ERR|Picture gone: refresh the list\n"
    w = max(8, min(MAX_W, w))
    h = max(8, min(MAX_H if y is None else MAX_TALL, h))
    par = max(500, min(2000, par))
    if y is not None:
        try:
            cards, ph, bits = keep(("tall", url, w, h, par),
                                   lambda: bitmap(fetch(url), w, h, par, even=even(url)))
        except NoPicture:
            return b"ERR|No picture here\n"
        except (OSError, ValueError, Image.DecompressionBombError):
            return b"ERR|The picture can't be shown\n"
        return piece(cards, ph, bits, y, max(1, rows or MAX_H), most)
    bits = size * 63 // 64 if size else None        # a photo compacts to a little more than its bitmap
    try:
        cards, ph, data = keep(("picture", url, w, h, par, bits),
                               lambda: render(fetch(url), w, h, par, bits, even(url)))
    except NoPicture:
        return b"ERR|No picture for this story\n"
    except (OSError, ValueError, Image.DecompressionBombError):
        return b"ERR|The picture can't be shown\n"
    head = f"PIC|{cards}|{ph}|{len(data)}\n".encode()
    if len(head) + len(data) > most:
        return f"BIG|{len(head) + len(data)}\n".encode()
    return head + data
