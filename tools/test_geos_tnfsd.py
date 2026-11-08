#!/usr/bin/python3
"""Tests for geos-tnfsd: python3 -m unittest tools/test_geos_tnfsd.py (from the checkout's top)."""

import importlib.util
import os
import shutil
import socket
import struct
import tempfile
import threading
import time
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("geos_tnfsd", os.path.join(HERE, "geos-tnfsd.py"))
tnfsd = importlib.util.module_from_spec(spec)
spec.loader.exec_module(tnfsd)
geosimg = tnfsd.geosimg
CVT = os.path.join(tnfsd.GEOS_ATARI, "ramdisk", "cvt-320k")


def quiet(*_):
    pass


class Client:
    """Just enough of FujiNet's side, on Server.request directly."""

    def __init__(self, server):
        self.server, self.conn, self.seq = server, 0, 0

    def call(self, cmd, body=b"", seq=None):
        self.seq = (self.seq + 1) & 0xff if seq is None else seq
        reply = self.server.request(struct.pack("<HBB", self.conn, self.seq, cmd) + body)
        conn, seq, rcmd = struct.unpack_from("<HBB", reply)
        assert (seq, rcmd) == (self.seq, cmd)
        return reply[4:]

    def mount(self):
        r = self.server.request(struct.pack("<HBBH", 0, 0, tnfsd.MOUNT, 0x0102) + b"/\0\0\0")
        self.conn = struct.unpack_from("<H", r)[0]
        return r[4:]

    def open(self, path):
        r = self.call(tnfsd.OPEN, struct.pack("<HH", 1, 0) + path.encode() + b"\0")
        return r[0], r[1] if r[0] == 0 else None

    def read_at(self, h, pos, n):
        r = self.call(tnfsd.LSEEK, struct.pack("<BBi", h, 0, pos))
        assert r[0] == 0 and struct.unpack_from("<I", r, 1)[0] == pos
        r = self.call(tnfsd.READ, struct.pack("<BH", h, n))
        assert r[0] == 0, r[0]
        return r[3:3 + struct.unpack_from("<H", r, 1)[0]]


class TnfsdTest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.mkdtemp(prefix="tnfsd.")
        for f in ("CALIFORN.CVT", "GEOTILE.CVT"):
            shutil.copy(os.path.join(CVT, f), self.dir)
        self.disk = tnfsd.Disk(self.dir, "BUILD", log=quiet)
        self.server = tnfsd.Server(self.disk, log=quiet)
        self.c = Client(self.server)

    def tearDown(self):
        shutil.rmtree(self.dir)

    def header(self, image):
        return image[geosimg.atr_offset(geosimg.DEFAULT_FIRST):][:256]

    def test_mount_version(self):
        r = self.c.mount()
        self.assertEqual(r[0], 0)
        self.assertEqual(r[2] << 8 | r[1], 0x0102)          # FujiNet needs 1.2 at least

    def test_directory_lists_the_image(self):
        self.c.mount()
        r = self.c.call(tnfsd.OPENDIRX, bytes([0, 0]) + struct.pack("<H", 0) + b"\0/\0")
        self.assertEqual(r[0], 0)
        h, count = r[1], struct.unpack_from("<H", r, 2)[0]
        self.assertEqual(count, 1)
        r = self.c.call(tnfsd.READDIRX, bytes([h, 0]))
        self.assertEqual(r[0], 0)
        n, status = r[1], r[2]
        self.assertEqual((n, status & tnfsd.DIRSTATUS_EOF), (1, 1))
        flags, size = struct.unpack_from("<BI", r, 5)
        self.assertEqual(flags, 0)
        self.assertEqual(size, len(self.disk.image))
        self.assertEqual(r[5 + 13:].split(b"\0")[0], b"BUILD.ATR")
        self.assertEqual(self.c.call(tnfsd.READDIRX, bytes([h, 0]))[0], tnfsd.EOF)
        self.assertEqual(self.c.call(tnfsd.CLOSEDIR, bytes([h]))[0], 0)
        # a pattern that doesn't match it
        r = self.c.call(tnfsd.OPENDIRX, bytes([0, 0]) + struct.pack("<H", 0) + b"*.XEX\0/\0")
        self.assertEqual(struct.unpack_from("<H", r, 2)[0], 0)

    def test_stat(self):
        self.c.mount()
        r = self.c.call(tnfsd.STAT, b"/BUILD.ATR\0")
        self.assertEqual(r[0], 0)
        mode, size = struct.unpack_from("<H", r, 1)[0], struct.unpack_from("<I", r, 7)[0]
        self.assertTrue(mode & tnfsd.S_IFREG)
        self.assertEqual(size, len(self.disk.image))
        self.assertEqual(self.c.call(tnfsd.STAT, b"/nothing\0")[0], tnfsd.ENOENT)

    def test_image_is_a_geos_volume_with_the_files(self):
        self.c.mount()
        rc, h = self.c.open("/BUILD.ATR")
        self.assertEqual(rc, 0)
        data = bytearray()
        r = self.c.call(tnfsd.LSEEK, struct.pack("<BBi", h, 0, 0))
        while True:
            r = self.c.call(tnfsd.READ, struct.pack("<BH", h, 512))
            if r[0] == tnfsd.EOF:
                break
            data += r[3:3 + struct.unpack_from("<H", r, 1)[0]]
        self.assertEqual(bytes(data), self.disk.image)
        path = os.path.join(self.dir, "out.atr.bin")
        open(path, "wb").write(data)
        _, vol = geosimg.load_image(path)
        self.assertEqual(vol.check(), [])
        names = sorted(geosimg.entry_name(e) for _, _, e in vol.entries())
        self.assertEqual(names, ["California", "GeoTile"])

    def test_retry_gets_the_same_reply(self):
        self.c.mount()
        _, h = self.c.open("/BUILD.ATR")
        first = self.c.read_at(h, 0, 512)
        again = self.c.call(tnfsd.READ, struct.pack("<BH", h, 512), seq=self.c.seq)  # a retry of the read
        self.assertEqual(again[3:], first)
        nxt = self.c.call(tnfsd.READ, struct.pack("<BH", h, 512))
        self.assertEqual(nxt[3:], self.disk.image[512:1024])

    def test_writes_are_refused(self):
        self.c.mount()
        _, h = self.c.open("/BUILD.ATR")
        self.assertEqual(self.c.call(tnfsd.WRITE, struct.pack("<BH", h, 1) + b"x")[0], tnfsd.EROFS)

    def test_rebuild_on_change(self):
        hdr = self.header(self.disk.image)
        serial = struct.unpack_from("<H", hdr, geosimg.OFF_BIG_SERIAL)[0]
        volid = struct.unpack_from("<H", hdr, geosimg.OFF_BIG_VOLID)[0]
        threading.Thread(target=self.disk.watch, kwargs={"every": 0.05, "settle": 0.2}, daemon=True).start()
        shutil.copy(os.path.join(CVT, "ROMA.CVT"), self.dir)
        for _ in range(100):
            time.sleep(0.05)
            if len(self.disk.files) == 3:
                break
        hdr = self.header(self.disk.image)
        self.assertEqual(struct.unpack_from("<H", hdr, geosimg.OFF_BIG_SERIAL)[0], serial + 1)
        self.assertEqual(struct.unpack_from("<H", hdr, geosimg.OFF_BIG_VOLID)[0], volid)
        path = os.path.join(self.dir, "out.bin")
        open(path, "wb").write(self.disk.image)
        _, vol = geosimg.load_image(path)
        self.assertIn("Roma", [geosimg.entry_name(e) for _, _, e in vol.entries()])

    def test_udp(self):
        sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]
        sock.close()
        threading.Thread(target=self.server.serve, args=("127.0.0.1", port), daemon=True).start()
        time.sleep(0.2)
        c = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        c.settimeout(2)
        c.sendto(struct.pack("<HBBH", 0, 0, tnfsd.MOUNT, 0x0102) + b"/\0\0\0", ("127.0.0.1", port))
        r, _ = c.recvfrom(1024)
        c.close()
        self.assertEqual(r[4], 0)


if __name__ == "__main__":
    unittest.main()
