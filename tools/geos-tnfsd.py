#!/usr/bin/python3
"""geos-tnfsd: a folder of GEOS files (.cvt) as a GEOS disk, for FujiNet over TNFS.

    tools/geos-tnfsd.py FOLDER [--port 16384] [--name BUILD] [--tracks 126]

A TNFS server (UDP, the protocol FujiNet's TNFS hosts speak) that serves one disk image, NAME.ATR (BUILD.ATR by
default): a big GEOS volume (geos-atari's drv/siodrv-big-atari.s, tools/geosimg.py) holding the folder's .cvt
files. Mounted in FujiNet's D2: it is GEOS's drive B, and its files are the folder's. Whenever the folder's .cvt
files change (added, rebuilt, deleted), and once they have stopped changing for a moment, the image is built again
with a new serial number in the disk header, so GEOS reads it afresh: open drive B again on DESK TOP to see it.

Uses: a program in development (cc65 builds into the folder: make, then open drive B on the Atari and run the new
build, nothing copied or remounted), and getting GEOS files from a PC (a C64 .cvt from the web, say) onto the
Atari: drop them into the folder, copy them from drive B to drive A on DESK TOP.

The disk is read-only: GEOS's writes to it fail (FujiNet mounts it read-only or read/write, either way). Only .cvt
files count, at most 144 of them (DESK TOP's limit), and they have to fit the volume (126 tracks: 8000K).
TNFS: https://github.com/FujiNetWIFI/fujinet-firmware/blob/master/lib/TNFSlib/tnfs-protocol.md (version 1.2).
"""

import argparse
import fnmatch
import os
import random
import socket
import struct
import sys
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
GEOS_ATARI = os.path.abspath(os.environ.get("GEOS_ATARI", os.path.join(HERE, "..", "..", "geos-atari")))
sys.path.insert(0, os.path.join(GEOS_ATARI, "tools"))
import geosimg  # noqa: E402

# TNFS commands, results and flags (fujinet-firmware lib/TNFSlib/tnfslib.h)
MOUNT, UMOUNT = 0x00, 0x01
OPENDIR, READDIR, CLOSEDIR, TELLDIR, SEEKDIR, OPENDIRX, READDIRX = 0x10, 0x11, 0x12, 0x15, 0x16, 0x17, 0x18
READ, WRITE, CLOSE, STAT, LSEEK, UNLINK, OPEN = 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x29
SIZE, FREE = 0x30, 0x31
OK, EPERM, ENOENT, EBADF, EINVAL, EROFS, ENOSYS, EOF = 0x00, 0x01, 0x02, 0x06, 0x0E, 0x14, 0x16, 0x21
DIRENTRY_DIR, DIRSTATUS_EOF = 0x01, 0x01
VERSION = (2, 1)            # minor, major: 1.2, what FujiNet asks for at least
MAX_READ = 512              # FujiNet's TNFS_MAX_READWRITE_PAYLOAD less a little: two sectors
S_IFDIR, S_IFREG = 0o040000, 0o100000


class Disk:
    """The folder's .cvt files as a big GEOS volume in an ATR, built again when they change."""

    def __init__(self, folder, name="BUILD", tracks=geosimg.DEFAULT_TRACKS, first=geosimg.DEFAULT_FIRST, log=print):
        self.folder, self.name, self.tracks, self.first, self.log = folder, name, tracks, first, log
        self.filename = name.upper() + ".ATR"
        self.volid = random.randrange(1, 0x10000)     # this disk's, so another one never looks the same to GEOS
        self.serial = 0
        self.image = b""
        self.mtime = int(time.time())
        self.lock = threading.Lock()
        self.files = None
        self.build()

    def scan(self):
        """The folder's .cvt files with their size and time: (name, size, mtime) sorted."""
        out = []
        for fn in os.listdir(self.folder):
            p = os.path.join(self.folder, fn)
            if fn.lower().endswith(".cvt") and os.path.isfile(p):
                st = os.stat(p)
                out.append((fn, st.st_size, st.st_mtime_ns))
        return sorted(out, key=lambda f: f[0].lower())

    def build(self, files=None):
        files = self.scan() if files is None else files
        self.serial = (self.serial + 1) & 0xffff
        vol = geosimg.Volume.format(self.tracks, self.name[:16], self.volid)
        added, skipped = [], []
        for fn, _, _ in files:
            if len(added) >= 144:
                skipped.append(f"{fn} (DESK TOP shows 144 files)")
                continue
            try:
                with open(os.path.join(self.folder, fn), "rb") as f:
                    cvt = f.read()
                name, blocks = vol.add_cvt(cvt)
                added.append(f"{name} ({blocks})")
            except (OSError, geosimg.GeosError) as e:
                skipped.append(f"{fn}: {e}")
        vol.set_header_field(geosimg.OFF_BIG_SERIAL, self.serial)
        last = self.first + self.tracks * 256 - 1
        image = bytearray(geosimg.atr_offset(self.first))
        image[0:16] = geosimg.atr_header(last)
        image += vol.data
        with self.lock:
            self.image = bytes(image)
            self.files = files
            self.mtime = int(time.time())
        self.log(f"{self.filename}: {len(added)} files, {vol.free_count()} of {vol.usable()} blocks free "
                 f"(serial {self.serial}){': ' + ', '.join(added) if added else ''}")
        for s in skipped:
            self.log(f"  left out: {s}")

    def watch(self, every=0.5, settle=1.0):
        """Build again once the .cvt files changed and stayed the same for `settle` seconds (make has finished)."""
        seen, since = self.files, None
        while True:
            time.sleep(every)
            try:
                now = self.scan()
            except OSError as e:
                self.log(f"{self.folder}: {e}")
                continue
            if now != seen:
                seen, since = now, time.monotonic()
            elif since is not None and now != self.files and time.monotonic() - since >= settle:
                self.build(now)
                since = None


class Session:
    def __init__(self):
        self.files = {}         # handle: position
        self.dirs = {}          # handle: (entries, position)
        self.last = None        # (sequence, command, reply): a retry gets the same reply again
        self.next = 1

    def handle(self, table):
        for _ in range(255):
            h = self.next
            self.next = self.next % 254 + 1
            if h not in table:
                return h
        return None


class Server:
    """TNFS over UDP: one root folder with the disk image in it."""

    def __init__(self, disk, log=print):
        self.disk, self.log = disk, log
        self.sessions = {}
        self.next_id = random.randrange(1, 0x10000)

    # --- the virtual file system: "/" and "/<NAME>.ATR" ---

    def lookup(self, path):
        p = path.strip("/")
        if p == "":
            return "dir"
        if p.upper() == self.disk.filename:
            return "file"
        return None

    def entries(self, pattern=""):
        name = self.disk.filename
        if pattern and not fnmatch.fnmatch(name.lower(), pattern.lower()):
            return []
        return [name]

    # --- requests ---

    def request(self, data):
        if len(data) < 4:
            return None
        conn, seq, cmd = struct.unpack_from("<HBB", data)
        body = data[4:]
        if cmd == MOUNT:
            return self.mount(seq, body)
        s = self.sessions.get(conn)
        if s is None:
            return struct.pack("<HBBB", conn, seq, cmd, EBADF)
        if s.last and s.last[0] == seq and s.last[1] == cmd:
            return s.last[2]            # a retry: the reply again (a READ mustn't move on twice)
        if cmd == UMOUNT:
            del self.sessions[conn]
            return struct.pack("<HBBB", conn, seq, cmd, OK)
        try:
            payload = self.command(s, cmd, body)
        except (IndexError, struct.error, UnicodeDecodeError):
            payload = bytes([EINVAL])
        reply = struct.pack("<HBB", conn, seq, cmd) + payload
        s.last = (seq, cmd, reply)
        return reply

    def mount(self, seq, body):
        conn = self.next_id
        self.next_id = self.next_id % 0xffff + 1
        self.sessions[conn] = Session()
        path = body[2:].split(b"\0")[0].decode("latin-1") if len(body) > 2 else ""
        self.log(f"mount {path or '/'} (session {conn:04x})")
        return struct.pack("<HBBBBBH", conn, seq, MOUNT, OK, VERSION[0], VERSION[1], 100)

    @staticmethod
    def cstr(b, at=0):
        end = b.index(0, at)
        return b[at:end].decode("latin-1"), end + 1

    def command(self, s, cmd, b):
        disk = self.disk
        if cmd in (OPENDIR, OPENDIRX):
            if cmd == OPENDIR:
                path, _ = self.cstr(b)
                pattern = ""
            else:
                pattern, at = self.cstr(b, 4)
                path, _ = self.cstr(b, at)
            if self.lookup(path) != "dir":
                return bytes([ENOENT])
            h = s.handle(s.dirs)
            if h is None:
                return bytes([EINVAL])
            names = self.entries(pattern)
            s.dirs[h] = [names, 0]
            if cmd == OPENDIR:
                return bytes([OK, h])
            return struct.pack("<BBH", OK, h, len(names))
        if cmd == READDIR:
            d = s.dirs.get(b[0])
            if d is None:
                return bytes([EBADF])
            if d[1] >= len(d[0]):
                return bytes([EOF])
            d[1] += 1
            return bytes([OK]) + d[0][d[1] - 1].encode("latin-1") + b"\0"
        if cmd == READDIRX:
            d = s.dirs.get(b[0])
            if d is None:
                return bytes([EBADF])
            names, pos = d
            if pos >= len(names):
                return bytes([EOF])
            out = b""
            for name in names[pos:]:
                with disk.lock:
                    size, mtime = len(disk.image), disk.mtime
                out += struct.pack("<BIII", 0, size, mtime, mtime) + name.encode("latin-1") + b"\0"
            d[1] = len(names)
            return struct.pack("<BBBH", OK, len(names) - pos, DIRSTATUS_EOF, pos) + out
        if cmd == TELLDIR:
            d = s.dirs.get(b[0])
            return struct.pack("<BI", OK, d[1]) if d else bytes([EBADF])
        if cmd == SEEKDIR:
            d = s.dirs.get(b[0])
            if d is None:
                return bytes([EBADF])
            d[1] = struct.unpack_from("<I", b, 1)[0]
            return bytes([OK])
        if cmd == CLOSEDIR:
            return bytes([OK if s.dirs.pop(b[0], None) is not None else EBADF])
        if cmd == STAT:
            path, _ = self.cstr(b)
            kind = self.lookup(path)
            if kind is None:
                return bytes([ENOENT])
            with disk.lock:
                size, mtime = (len(disk.image), disk.mtime) if kind == "file" else (0, disk.mtime)
            mode = (S_IFDIR | 0o555) if kind == "dir" else (S_IFREG | 0o444)
            return struct.pack("<BHHHIIII", OK, mode, 0, 0, size, mtime, mtime, mtime) + b"\0\0"
        if cmd == OPEN:
            path, _ = self.cstr(b, 4)
            kind = self.lookup(path)
            if kind is None:
                return bytes([ENOENT])
            if kind == "dir":
                return bytes([EINVAL])
            h = s.handle(s.files)
            if h is None:
                return bytes([EINVAL])
            s.files[h] = 0
            self.log(f"open {disk.filename}")
            return bytes([OK, h])
        if cmd == READ:
            h, want = b[0], struct.unpack_from("<H", b, 1)[0]
            if h not in s.files:
                return bytes([EBADF])
            pos = s.files[h]
            with disk.lock:
                chunk = disk.image[pos:pos + min(want, MAX_READ)]
            if not chunk:
                return bytes([EOF])
            s.files[h] = pos + len(chunk)
            return struct.pack("<BH", OK, len(chunk)) + chunk
        if cmd == WRITE:
            return bytes([EROFS])
        if cmd == LSEEK:
            h, how, off = b[0], b[1], struct.unpack_from("<i", b, 2)[0]
            if h not in s.files:
                return bytes([EBADF])
            with disk.lock:
                size = len(disk.image)
            base = {0: 0, 1: s.files[h], 2: size}.get(how)
            if base is None or base + off < 0:
                return bytes([EINVAL])
            s.files[h] = base + off
            return struct.pack("<BI", OK, s.files[h])
        if cmd == CLOSE:
            return bytes([OK if s.files.pop(b[0], None) is not None else EBADF])
        if cmd in (SIZE, FREE):
            with disk.lock:
                kb = len(disk.image) // 1024
            return struct.pack("<BI", OK, kb if cmd == SIZE else 0)
        if cmd == UNLINK:
            return bytes([EROFS])
        return bytes([ENOSYS])

    def serve(self, host, port):
        sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        sock.bind((host, port))
        self.log(f"TNFS on {host}:{port}, serving {self.disk.filename} from {self.disk.folder}")
        while True:
            data, addr = sock.recvfrom(1024)
            reply = self.request(data)
            if reply is not None:
                sock.sendto(reply, addr)


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    p.add_argument("folder", help="the folder with the .cvt files")
    p.add_argument("--host", default="0.0.0.0")
    p.add_argument("--port", type=int, default=16384, help="TNFS's port (default %(default)s)")
    p.add_argument("--name", help="disk name and image name (default: the folder's name, BUILD for 'build')")
    p.add_argument("--tracks", type=int, default=geosimg.DEFAULT_TRACKS,
                   help="the GEOS driver's BIG_TRACKS (default %(default)s)")
    args = p.parse_args(argv)
    folder = os.path.abspath(args.folder)
    if not os.path.isdir(folder):
        raise SystemExit(f"{folder}: not a folder")
    name = args.name or os.path.basename(folder.rstrip("/")) or "GEOS"
    name = "".join(c for c in name.upper() if c.isalnum() or c in "-_")[:16] or "GEOS"

    def log(msg):
        print(time.strftime("%H:%M:%S"), msg, flush=True)

    disk = Disk(folder, name, args.tracks, log=log)
    threading.Thread(target=disk.watch, daemon=True).start()
    try:
        Server(disk, log).serve(args.host, args.port)
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
