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
GEOS_ATARI = os.path.abspath(os.environ.get("GEOS_ATARI", os.path.join(HERE, "..", "..", "geos-atari")))
CVT = os.path.join(GEOS_ATARI, "ramdisk", "cvt-320k")


def quiet(*_):
    pass


def read(path):
    with open(path, "rb") as f:
        return f.read()


def write(path, data):
    with open(path, "wb") as f:
        f.write(data)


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


class GeosimgCopyTest(unittest.TestCase):
    def test_geosimg_is_geos_atari_s(self):
        # geos-tnfsd's geosimg.py is a copy of geos-atari's, which goes with its big SIO driver: they must not drift
        theirs = os.path.join(GEOS_ATARI, "tools", "geosimg.py")
        if not os.path.exists(theirs):
            self.skipTest(f"no geos-atari at {GEOS_ATARI}")
        self.assertEqual(read(os.path.join(HERE, "geosimg.py")), read(theirs),
                         f"tools/geosimg.py isn't geos-atari's: cp {theirs} tools/")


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
        write(path, data)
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

    def test_read_only_refuses_writes(self):
        disk = tnfsd.Disk(self.dir, "BUILD", log=quiet, writable=False)
        c = Client(tnfsd.Server(disk, log=quiet))
        c.mount()
        _, h = c.open("/BUILD.ATR")
        c.call(tnfsd.LSEEK, struct.pack("<BBi", h, 0, geosimg.atr_offset(geosimg.DEFAULT_FIRST)))
        self.assertEqual(c.call(tnfsd.WRITE, struct.pack("<BH", h, 1) + b"x")[0], tnfsd.EROFS)

    # GEOS writing: a copy of the volume changed with geosimg, its changed blocks written as FujiNet would

    def geos_writes(self, change, only=None):
        """change(vol) on a copy of the disk; its changed blocks through TNFS WRITE (only: just these block numbers)"""
        old = self.disk.volume()
        new = geosimg.Volume(old.tracks, bytes(old.data))
        new.cursor = 0                              # where geosimg allocates from (format() sets it)
        change(new)
        base = geosimg.atr_offset(geosimg.DEFAULT_FIRST)
        if not self.c.conn:
            self.c.mount()
            self.h = self.c.open("/BUILD.ATR")[1]
        if not self.disk.fresh:                     # (GEOS opens drive B: it reads the disk header)
            self.c.read_at(self.h, self.disk.header, 256)
        changed = [i for i in range(len(new.data) // 256) if new.data[i * 256:i * 256 + 256] != old.data[i * 256:i * 256 + 256]]
        for i in changed if only is None else [i for i in changed if i in only]:
            self.c.call(tnfsd.LSEEK, struct.pack("<BBi", self.h, 0, base + i * 256))
            r = self.c.call(tnfsd.WRITE, struct.pack("<BH", self.h, 256) + bytes(new.data[i * 256:i * 256 + 256]))
            self.assertEqual(r[0], 0)
        return changed

    def test_geos_saves_a_file(self):
        roma = read(os.path.join(CVT, "ROMA.CVT"))
        self.geos_writes(lambda v: v.add_cvt(roma))
        self.assertTrue(self.disk.write_back())
        self.assertIn("Roma.cvt", os.listdir(self.dir))
        cvt = read(os.path.join(self.dir, "Roma.cvt"))
        vol = geosimg.Volume.format(geosimg.DEFAULT_TRACKS, "T")
        self.assertEqual(vol.add_cvt(cvt)[0], "Roma")       # a GEOS file again
        self.assertEqual(vol.check(), [])
        self.assertEqual(sorted(f for f in os.listdir(self.dir) if f != tnfsd.ORDER),
                         ["CALIFORN.CVT", "GEOTILE.CVT", "Roma.cvt"])       # nothing else

    @staticmethod
    def move(v, name, ts, k):
        """DESK TOP moving an icon: its entry into slot k of directory block ts, its old slot cleared"""
        old, off, e = v.find(name)
        b = v.block(*old)
        b[off:off + geosimg.DIR_ENTRY_LEN] = bytes(geosimg.DIR_ENTRY_LEN)
        v.put(*old, b)
        b = v.block(*ts)
        at = geosimg.FRST_FILE_ENTRY + k * geosimg.ENTRY_SPACING
        b[at:at + geosimg.DIR_ENTRY_LEN] = e
        v.put(*ts, b)

    def test_moved_icons_stay_where_they_are_after_a_rebuild(self):
        def change(v):
            self.move(v, "GeoTile", (1, 1), 5)
            self.move(v, "California", v.border_block(), 2)
        self.geos_writes(change)
        self.assertTrue(self.disk.write_back())
        self.assertIn(tnfsd.ORDER, os.listdir(self.dir))
        shutil.copy(os.path.join(CVT, "ROMA.CVT"), self.dir)       # the directory changes: a rebuild
        self.disk.build()
        vol = self.disk.volume()
        self.assertEqual(vol.layout()["pages"], [["Roma", None, None, None, None, "GeoTile", None, None]])
        self.assertEqual(vol.layout()["border"], [None, None, "California", None, None, None, None, None])
        self.assertEqual(vol.check(), [])

    def test_order_of_many_pages(self):
        for f in sorted(os.listdir(CVT))[:20]:
            shutil.copy(os.path.join(CVT, f), self.dir)
        self.disk.build()
        vol = self.disk.volume()
        blocks = list(vol.dir_blocks())
        self.assertGreater(len(blocks), 2)
        self.assertEqual({t for t, _ in blocks}, {1})           # the directory on track 1, as DESK TOP has it
        first = vol.layout()["pages"][0][0]
        self.geos_writes(lambda v: self.move(v, first, blocks[2], 7))
        self.assertTrue(self.disk.write_back())
        self.disk.build()
        pages = self.disk.volume().layout()["pages"]
        self.assertEqual(pages[0][0], None)
        self.assertEqual(pages[2][7], first)
        self.assertEqual(self.disk.volume().check(), [])

    def test_directory_off_track_1_is_a_problem(self):
        vol = geosimg.Volume.format(geosimg.DEFAULT_TRACKS, "T")
        new = vol.alloc()                                       # a block of track 2: as an old geosimg did
        b = vol.block(1, 1)
        b[0:2] = bytes(new)
        vol.put(1, 1, b)
        empty = bytearray(256)
        empty[1] = 0xff
        vol.put(*new, empty)
        vol.update_free()
        self.assertEqual(vol.check(), [f"directory block {new} isn't on track 1: DESK TOP writes it to (1,{new[1]})"])

    def test_repack_puts_the_directory_on_track_1(self):
        vol = geosimg.Volume.format(geosimg.DEFAULT_TRACKS, "OLD", 0x4321)
        vol.cursor = 0
        for f in sorted(os.listdir(CVT))[:12]:
            vol.add_cvt(read(os.path.join(CVT, f)))
        old = list(vol.dir_blocks())[1]                         # page 2 moved off track 1, as an old geosimg had it
        new = vol.alloc()
        vol.put(*new, vol.block(*old))
        vol.set_free(vol.index(*old), True)
        b = vol.block(1, 1)
        b[0:2] = bytes(new)
        vol.put(1, 1, b)
        self.move(vol, sorted(vol.layout()["pages"][0])[-1], vol.border_block(), 4)
        vol.update_free()
        self.assertEqual(len(vol.check()), 1)
        layout = vol.layout()
        re = geosimg.repack(vol)
        self.assertEqual(re.check(), [])
        self.assertEqual({t for t, _ in re.dir_blocks()}, {1})
        self.assertEqual(re.layout(), layout)
        self.assertEqual(re.get_header_field(geosimg.OFF_BIG_VOLID), 0x4321)
        self.assertEqual(re.get_header_field(geosimg.OFF_BIG_SERIAL), 1)

    def test_repack_refuses_a_damaged_disk(self):
        vol = self.disk.volume()
        _, off, e = vol.find("GeoTile")
        vol.set_free(vol.index(e[geosimg.OFF_DE_TR_SC], e[geosimg.OFF_DE_TR_SC + 1]), True)
        vol.update_free()
        with self.assertRaises(geosimg.GeosError):
            geosimg.repack(vol)

    def test_geos_deletes_a_file(self):
        self.geos_writes(lambda v: v.delete("GeoTile"))
        self.assertTrue(self.disk.write_back())
        self.assertNotIn("GEOTILE.CVT", os.listdir(self.dir))
        self.assertEqual(os.listdir(os.path.join(self.dir, tnfsd.TRASH)), ["GEOTILE.CVT"])

    def test_half_written_waits(self):
        roma = read(os.path.join(CVT, "ROMA.CVT"))
        header = 0                                  # (1,0): the disk header, written last by GEOS (PutDirHead)
        changed = self.geos_writes(lambda v: v.add_cvt(roma), only=set())
        self.geos_writes(lambda v: v.add_cvt(roma), only=set(changed) - {header})
        self.assertFalse(self.disk.write_back())    # the BAM and the directory don't agree yet
        self.assertNotIn("Roma.cvt", os.listdir(self.dir))

    def test_write_back_is_not_a_change(self):
        roma = read(os.path.join(CVT, "ROMA.CVT"))
        serial = self.disk.serial
        threading.Thread(target=self.disk.watch, kwargs={"every": 0.05, "settle": 0.2, "hold": 0.3},
                         daemon=True).start()
        self.geos_writes(lambda v: v.add_cvt(roma))
        for _ in range(60):
            time.sleep(0.05)
            if "Roma.cvt" in os.listdir(self.dir):
                break
        time.sleep(1.0)                             # long enough for a rebuild, if it took it for a change
        self.assertIn("Roma.cvt", os.listdir(self.dir))
        self.assertEqual(self.disk.serial, serial)
        self.assertFalse(self.disk.dirty)

    def test_half_written_is_reported_and_the_folder_still_watched(self):
        logs = []
        self.disk.log = logs.append
        roma = read(os.path.join(CVT, "ROMA.CVT"))
        old = self.disk.volume()
        new = geosimg.Volume(old.tracks, bytes(old.data))
        new.cursor = 0
        new.add_cvt(roma)
        self.geos_writes(lambda v: None)            # (drive B open)

        def put(i):
            self.c.call(tnfsd.LSEEK, struct.pack("<BBi", self.h, 0, self.disk.header + i * 256))
            self.c.call(tnfsd.WRITE, struct.pack("<BH", self.h, 256) + bytes(new.data[i * 256:i * 256 + 256]))
        for i in range(1, len(new.data) // 256):    # all but the disk header (block 0)
            if new.data[i * 256:i * 256 + 256] != old.data[i * 256:i * 256 + 256]:
                put(i)
        serial = self.disk.serial
        threading.Thread(target=self.disk.watch, kwargs={"every": 0.05, "settle": 0.1, "hold": 0.2,
                                                         "stuck_after": 0.3}, daemon=True).start()
        shutil.copy(os.path.join(CVT, "UNIVERSI.CVT"), self.dir)     # the directory changes meanwhile
        time.sleep(1.0)
        kept = os.listdir(os.path.join(self.dir, tnfsd.TRASH))
        self.assertEqual(len([f for f in kept if f.endswith("-unfinished.atr")]), 1)     # reported once
        self.assertTrue(any("half-written" in m for m in logs))
        self.assertTrue(any("the directory changed" in m for m in logs))
        self.assertEqual(self.disk.serial, serial)                  # not built again over GEOS's writes
        put(0)                                      # GEOS finishes: the header
        for _ in range(60):                         # the served image's serial: build() counts disk.serial up
            time.sleep(0.05)                        # before the new image is in place
            if self.disk.volume().get_header_field(geosimg.OFF_BIG_SERIAL) != serial:
                break
        self.assertIn("Roma.cvt", os.listdir(self.dir))             # saved, then the directory's change read in
        self.assertNotEqual(self.disk.serial, serial)
        self.assertIn("UNIVERSITY", [geosimg.entry_name(e).upper() for _, _, e in self.disk.volume().entries()])

    # --- a restart: FujiNet's connection kept ---

    def test_a_restart_keeps_fujinets_connection(self):
        self.c.mount()
        h = self.c.open("/BUILD.ATR")[1]
        first = self.c.read_at(h, self.disk.header, 128)
        self.server.save_state()                    # stopped ...
        disk = tnfsd.Disk(self.dir, "BUILD", log=quiet)
        self.server = self.c.server = tnfsd.Server(disk, log=quiet)
        self.server.load_state()                    # ... and started again
        self.assertFalse(os.path.exists(os.path.join(self.dir, tnfsd.STATE)))      # used once
        r = self.c.call(tnfsd.READ, struct.pack("<BH", h, 128))   # on from where it was, no seek
        self.assertEqual(r[0], 0)
        self.assertEqual(r[3:], disk.image[disk.header + 128:disk.header + 256])
        self.assertNotEqual(first, b"")

    def test_an_unknown_connection_is_told_once(self):
        logs = []
        self.server.log = logs.append
        self.c.conn = 0x1234
        self.assertEqual(self.c.call(tnfsd.READ, struct.pack("<BH", 1, 128))[0], tnfsd.EBADF)
        self.assertEqual(self.c.call(tnfsd.READ, struct.pack("<BH", 1, 128))[0], tnfsd.EBADF)
        self.assertEqual(len([m for m in logs if "1234" in m]), 1)

    # --- GEOS writing from before a rebuild ---

    def old_view_writes(self, vol, change):
        """GEOS changing vol (as it read it before the rebuild), its blocks written without reading the disk again"""
        new = geosimg.Volume(vol.tracks, bytes(vol.data))
        new.cursor = 0
        change(new)
        for i in range(len(new.data) // 256):
            if new.data[i * 256:i * 256 + 256] != vol.data[i * 256:i * 256 + 256]:
                self.c.call(tnfsd.LSEEK, struct.pack("<BBi", self.h, 0, self.disk.header + i * 256))
                self.assertEqual(self.c.call(tnfsd.WRITE, struct.pack("<BH", self.h, 256)
                                             + bytes(new.data[i * 256:i * 256 + 256]))[0], 0)

    def test_write_from_before_a_rebuild_is_kept_aside(self):
        self.geos_writes(lambda v: None)            # (GEOS has drive B open)
        before = self.disk.volume()
        volid = self.disk.volid
        shutil.copy(os.path.join(CVT, "ROMA.CVT"), self.dir)       # the directory changes: built again
        self.disk.build()
        self.assertNotEqual(self.disk.volid, volid)
        listing = sorted(os.listdir(self.dir))
        geotile = read(os.path.join(self.dir, "GEOTILE.CVT"))
        self.old_view_writes(before, lambda v: v.add_cvt(read(os.path.join(CVT, "UNIVERSI.CVT"))))
        self.assertTrue(self.disk.stale)
        self.assertTrue(self.disk.write_back())
        self.assertEqual(sorted(os.listdir(self.dir)), sorted(listing + [tnfsd.TRASH]))   # nothing saved
        self.assertEqual(read(os.path.join(self.dir, "GEOTILE.CVT")), geotile)
        kept = [f for f in os.listdir(os.path.join(self.dir, tnfsd.TRASH)) if f.startswith("drive-B-")]
        self.assertEqual(len(kept), 1)
        self.assertFalse(self.disk.stale)
        self.assertEqual(self.disk.volume().check(), [])          # drive B is the directory again

    def test_old_volume_id_in_a_header_is_stale(self):
        self.geos_writes(lambda v: None)
        old_header = bytes(self.disk.volume().header)
        self.disk.build()
        self.c.read_at(self.h, self.disk.header, 256)          # read the new header, then wrote the old one back
        self.c.call(tnfsd.LSEEK, struct.pack("<BBi", self.h, 0, self.disk.header))
        self.c.call(tnfsd.WRITE, struct.pack("<BH", self.h, 256) + old_header)
        self.assertTrue(self.disk.stale)

    def test_write_after_reading_the_new_build_is_saved(self):
        self.geos_writes(lambda v: None)
        shutil.copy(os.path.join(CVT, "ROMA.CVT"), self.dir)
        self.disk.build()
        self.geos_writes(lambda v: v.delete("GeoTile"))         # (it opens drive B again first: reads the header)
        self.assertFalse(self.disk.stale)
        self.assertTrue(self.disk.write_back())
        self.assertNotIn("GEOTILE.CVT", os.listdir(self.dir))

    # --- plain files ---

    def download(self, name, data):
        """a file as the FujiNet Terminal saves a download: a data file of its class"""
        return tnfsd.plain_cvt(name, data, time.time())

    def test_plain_file_on_the_geos_disk(self):
        data = bytes(range(256)) * 3 + b"end"
        write(os.path.join(self.dir, "GAME.XEX"), data)
        self.disk.build()
        vol = self.disk.volume()
        entry, header, kind, got = geosimg.parse_cvt(vol.to_cvt("GAME.XEX"))
        self.assertEqual((kind, got, entry[22]), ("SEQ", data, tnfsd.DATA))
        self.assertEqual(bytes(header[75:93]), tnfsd.PLAIN_CLASS)
        self.assertEqual(vol.check(), [])
        self.assertTrue(self.disk.write_back())             # (unchanged: nothing written)
        self.assertEqual(read(os.path.join(self.dir, "GAME.XEX")), data)

    def test_a_file_too_big_leaves_the_others_room(self):
        # (first in alphabetical order: its blocks were kept, every file after it "disk full")
        free = self.disk.volume().free_count()             # (without it)
        write(os.path.join(self.dir, "BIG.ATR"), bytes(self.disk.volume().usable() * 254 + 1))
        logged = []
        self.disk.log = logged.append
        self.disk.build()
        vol = self.disk.volume()
        self.assertIsNone(vol.find("BIG.ATR"))
        self.assertIsNotNone(vol.find("California"))
        self.assertIsNotNone(vol.find("GeoTile"))
        self.assertEqual(vol.check(), [])
        self.assertEqual(vol.free_count(), free)
        self.assertTrue(any("BIG.ATR" in m and "disk full" in m for m in logged))

    def test_long_plain_name_is_cut(self):
        write(os.path.join(self.dir, "A VERY LONG FILE NAME.ATR"), b"x" * 10)
        self.disk.build()
        self.assertIsNotNone(self.disk.volume().find("A VERY LONG FILE"))

    def test_download_saved_as_a_plain_file(self):
        data = b"\x96\x02" + bytes(500)                   # (an .ATR's start)
        self.geos_writes(lambda v: v.add_cvt(self.download("DEMO.ATR", data)))
        self.assertTrue(self.disk.write_back())
        self.assertIn("DEMO.ATR", os.listdir(self.dir))
        self.assertNotIn("DEMO.ATR.cvt", os.listdir(self.dir))
        self.assertEqual(read(os.path.join(self.dir, "DEMO.ATR")), data)

    def test_plain_file_deleted_on_geos(self):
        write(os.path.join(self.dir, "GAME.XEX"), b"abc")
        self.disk.build()
        self.geos_writes(lambda v: v.delete("GAME.XEX"))
        self.assertTrue(self.disk.write_back())
        self.assertNotIn("GAME.XEX", os.listdir(self.dir))
        self.assertIn("GAME.XEX", os.listdir(os.path.join(self.dir, tnfsd.TRASH)))

    def test_fujinet_sees_plain_files(self):
        data = b"\x96\x02" + bytes(range(256)) * 4
        write(os.path.join(self.dir, "Disk.atr"), data)
        self.disk.build()
        self.c.mount()
        r = self.c.call(tnfsd.OPENDIR, b"/\0")
        h, names = r[1], []
        while True:
            r = self.c.call(tnfsd.READDIR, bytes([h]))
            if r[0] != 0:
                break
            names.append(r[1:].split(b"\0")[0].decode())
        self.assertEqual(names, ["BUILD.ATR", "Disk.atr"])  # (not the .cvt files: they're on the image)
        r = self.c.call(tnfsd.STAT, b"/DISK.ATR\0")
        self.assertEqual(struct.unpack_from("<I", r, 7)[0], len(data))
        err, fh = self.c.open("/Disk.atr")
        self.assertEqual(err, 0)
        self.assertEqual(self.c.read_at(fh, 300, 100), data[300:400])
        self.c.call(tnfsd.LSEEK, struct.pack("<BBi", fh, 0, 16))     # FujiNet writing to it, mounted
        r = self.c.call(tnfsd.WRITE, struct.pack("<BH", fh, 3) + b"XYZ")
        self.assertEqual(r[0], 0)
        self.assertEqual(read(os.path.join(self.dir, "Disk.atr"))[16:19], b"XYZ")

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
        self.assertNotEqual(struct.unpack_from("<H", hdr, geosimg.OFF_BIG_VOLID)[0], volid)    # (a new build)
        path = os.path.join(self.dir, "out.bin")
        write(path, self.disk.image)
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
