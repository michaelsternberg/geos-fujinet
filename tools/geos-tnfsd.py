#!/usr/bin/python3
"""geos-tnfsd: a directory of GEOS files (.cvt) as a GEOS disk, for FujiNet over TNFS.

    tools/geos-tnfsd.py DIRECTORY [--port 16384] [--name BUILD] [--tracks 126] [--read-only]

A TNFS server (UDP, the protocol FujiNet's TNFS hosts speak) that serves one disk image, NAME.ATR (BUILD.ATR by
default): a big GEOS volume (geos-atari's drv/siodrv-big-atari.s, tools/geosimg.py) holding the directory's .cvt
files. Mounted in FujiNet's D2: it is GEOS's drive B, and its files are the directory's.

Both ways:
- The directory to GEOS: whenever its .cvt files change (added, rebuilt, deleted), once they have stopped changing
  for a moment and GEOS isn't writing, the image is built again with a new serial number in the disk header, so
  GEOS reads it afresh: open drive B again on DESK TOP to see it.
- GEOS to the directory (unless --read-only; FujiNet mounts the image read/write): GEOS's writes change the image,
  and once GEOS has stopped writing for a moment and the disk is consistent, every file new or changed on it is
  written to the directory as a .cvt, and a file deleted on it moves from the directory to .geos-trash/ in it. These
  don't count as the directory changing (no rebuild).

Uses: a program in development (cc65 builds into the directory: make, then open drive B on the Atari and run the new
build, nothing copied or remounted; what it saves on drive B lands in the directory), and moving GEOS files between
a PC and the Atari (a C64 .cvt from the web onto the Atari, a geoWrite document off it).

Plain files too (anything not .cvt, not hidden): on the GEOS disk as data files ("FujiTerm File", the class the
FujiNet Terminal gives a download), so a PC's file can be sent from the Atari; and a file of that class, or a
non-GEOS one, saved on the GEOS disk is written to the directory as it is, under its own name (GAME.XEX, not
GAME.XEX.cvt), so a download is usable on the PC. FujiNet sees the directory's plain files too, beside the image: an
.ATR to mount, an .XEX to boot, from its CONFIG.

At most 144 files (DESK TOP's limit), and they have to fit the volume (126 tracks: 8000K).
Don't change a file on both sides at once: the directory's version is only read in when GEOS isn't writing.

A rebuild lays the files out afresh, so GEOS must read drive B again before it writes (open it again on DESK TOP):
GEOS writing from what it read before would put blocks over other files'. That's caught, and the directory isn't
touched: each build has a new volume ID (OFF_BIG_VOLID, which GEOS writes back with the disk header and never
changes), and GEOS must have read the new header before it writes. A write from before is kept aside, the image
as GEOS left it in .geos-trash/drive-B-<time>.atr (geosimg.py extract gets a file off it), and drive B is built
again from the directory.
If GEOS leaves drive B half-written (nothing written for a minute, the disk still inconsistent: a program
waiting in a dialog, or one that stopped), that's logged, with what's wrong, and the image as it is kept in
.geos-trash/drive-B-<time>-unfinished.atr; the directory is still watched, and its changes are read in once GEOS
has finished.

Where DESK TOP shows each file (its page and place, or the border) is kept: when GEOS has changed it (an icon
moved), it's written to .geos-tnfsd-order.json in the directory, and each build puts the files back there; new files
take the first free places, as GEOS gives them.

Restarting geos-tnfsd (Ctrl+C, or kill) keeps FujiNet's connection: it's saved in .geos-tnfsd-sessions.json
when the server stops and taken up when it starts, so the Atari carries on without a reboot (open drive B again
on DESK TOP: it's built afresh). A connection from before a start without that file (the server was killed
hard) is refused, and the log says to mount the disk again.
TNFS: https://github.com/FujiNetWIFI/fujinet-firmware/blob/master/lib/TNFSlib/tnfs-protocol.md (version 1.2).
"""

import argparse
import fnmatch
import json
import os
import signal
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


TRASH = ".geos-trash"
STATE = ".geos-tnfsd-sessions.json"     # FujiNet's connections when the server stopped: taken up again on a start
ORDER = ".geos-tnfsd-order.json"        # where DESK TOP shows each file (pages, border), as GEOS last left it
STUCK = 60.0                            # seconds drive B can stay half-written (GEOS idle) before that's reported
UNSAFE = set('/\\:*?"<>|')

# a plain file on the GEOS disk: a data file of the FujiNet Terminal's download class, with its icon (a page with an
# arrow: apps/icons/download.txt)
PLAIN_CLASS = b"FujiTerm File V1.0"
PLAIN_ICON = bytes([
    0x3f, 0xff, 0x00, 0x20, 0x01, 0x80, 0x20, 0x01, 0x40, 0x20, 0x71, 0x20, 0x20, 0x71, 0x10, 0x20, 0x71, 0xf8, 0x20,
    0x70, 0x08, 0x20, 0x70, 0x08, 0x20, 0x70, 0x08, 0x27, 0xff, 0x08, 0x23, 0xfe, 0x08, 0x21, 0xfc, 0x08, 0x20, 0xf8,
    0x08, 0x20, 0x70, 0x08, 0x20, 0x20, 0x08, 0x20, 0x00, 0x08, 0x27, 0xff, 0x88, 0x27, 0xff, 0x88, 0x20, 0x00, 0x08,
    0x20, 0x00, 0x08, 0x3f, 0xff, 0xf8])
DATA, SEQUENTIAL = 3, 0


def plain_cvt(name, data, mtime):
    """A plain file as a GEOS data file (a .cvt), named name (16 characters at most)."""
    t = time.localtime(mtime)
    e = bytearray(254)
    e[0] = 0x83
    e[3:19] = name.encode("latin-1")[:16].ljust(16, b"\xa0")
    e[21], e[22] = SEQUENTIAL, DATA
    e[23:28] = bytes([t.tm_year % 100, t.tm_mon, t.tm_mday, t.tm_hour, t.tm_min])
    e[28:30] = ((len(data) + 253) // 254 + 1).to_bytes(2, "little")
    e[30:58] = b"SEQ formatted GEOS file V1.0"
    h = bytearray(254)                          # the header block, without its link
    h[0:3] = bytes([3, 21, 0x80 | 63])
    h[3:66] = PLAIN_ICON
    h[66], h[67], h[68] = 0x83, DATA, SEQUENTIAL
    h[75:75 + len(PLAIN_CLASS)] = PLAIN_CLASS
    note = b"A plain file (not GEOS's): in the directory on the PC as it is."
    h[158:158 + len(note)] = note
    return bytes(e) + bytes(h) + data


def is_plain(cvt):
    """A GEOS file that's written to the directory as it is: sequential, and not GEOS's (no type), or the FujiNet
    Terminal's download or its XMODEM LOG (a transfer that failed: to be looked at on the PC), ATR Import's disk
    image, or a file DOS File Copy took off a DOS disk. Its data then, else None."""
    entry, header, kind, data = geosimg.parse_cvt(cvt)
    if kind != "SEQ":
        return None
    cls = bytes(header[75:75 + 13])
    if entry[22] == 0 or cls.startswith((b"FujiTerm File", b"FujiTerm Log ", b"ATR Image", b"Atari File")):
        return data
    return None


def plain_name(fn):
    """A file in the directory: a plain one (not a .cvt, not hidden)."""
    return not fn.startswith(".") and not fn.lower().endswith(".cvt")


def entry_norm(cvt):
    """A .cvt without its block addresses (they change with the volume's layout): what to compare."""
    b = bytearray(cvt)
    b[1:3] = b"\0\0"
    b[19:21] = b"\0\0"
    return bytes(b)


def safe_name(name):
    """A GEOS file name as a file name on the PC."""
    out = "".join("_" if c in UNSAFE or ord(c) < 32 else c for c in name).strip(" .")
    return out or "file"


class Disk:
    """The directory's .cvt files as a big GEOS volume in an ATR, built again when they change; with writable, GEOS's
    changes written back to the directory."""

    def __init__(self, folder, name="BUILD", tracks=geosimg.DEFAULT_TRACKS, first=geosimg.DEFAULT_FIRST, log=print,
                 writable=True):
        self.folder, self.name, self.tracks, self.first, self.log = folder, name, tracks, first, log
        self.writable = writable
        self.filename = name.upper() + ".ATR"
        self.volid = 0              # a new one each build (build()): another disk, or a rebuild, never looks the same
        self.fresh = False          # GEOS has read this build's header (it writes as this build has it)
        self.stale = False          # GEOS wrote as an earlier build had it (or before reading this one)
        self.header = geosimg.atr_offset(first)       # the disk header's place in the image
        self.serial = 0
        self.image = bytearray()
        self.mtime = int(time.time())
        self.lock = threading.RLock()
        self.files = None           # the directory as last read in or written (scan())
        self.known = {}             # GEOS name: (entry_norm(cvt), file name in the directory), as last read or written
        self.dirty = False          # GEOS wrote since the last write-back
        self.lastwrite = 0.0        # time.monotonic() of GEOS's last write
        self.problems = []          # what the last write-back found wrong with the disk (it waited)
        self.layout = None          # the pages and border as last built or saved (ORDER)
        self.build()

    def scan(self):
        """The directory's files, .cvt and plain, with their size and time: (name, size, mtime) sorted."""
        out = []
        for fn in os.listdir(self.folder):
            p = os.path.join(self.folder, fn)
            if not fn.startswith(".") and os.path.isfile(p):
                st = os.stat(p)
                out.append((fn, st.st_size, st.st_mtime_ns))
        return sorted(out, key=lambda f: f[0].lower())

    def volume(self):
        """The image's GEOS volume (a copy)."""
        with self.lock:
            return geosimg.Volume(self.tracks, bytes(self.image[geosimg.atr_offset(self.first):]))

    def build(self, files=None):
        files = self.scan() if files is None else files
        with self.lock:
            if self.image:          # GEOS counts the serial up too: on from the image's
                self.serial = max(self.serial, self.volume().get_header_field(geosimg.OFF_BIG_SERIAL))
            self.serial = (self.serial + 1) & 0xffff
        old = self.volid
        while self.volid in (0, old):
            self.volid = random.randrange(1, 0x10000)
        vol = geosimg.Volume.format(self.tracks, self.name[:16], self.volid)
        added, skipped, known = [], [], {}
        for fn, size, _ in files:
            if len(added) >= 144:
                skipped.append(f"{fn} (DESK TOP shows 144 files)")
                continue
            try:
                p = os.path.join(self.folder, fn)
                with open(p, "rb") as f:
                    cvt = f.read()
                if plain_name(fn):          # (a plain file: as a data file, its name cut to 16 characters)
                    cvt = plain_cvt(fn[:16], cvt, os.stat(p).st_mtime)
                name, blocks = vol.add_cvt(cvt)
                known[name] = (entry_norm(vol.to_cvt(name)), fn)
                added.append(f"{name} ({blocks})")
            except (OSError, geosimg.GeosError) as e:     # (the volume as it was: the others still go on)
                skipped.append(f"{fn} ({(size + 1023) // 1024}K): {e}")
        order = self.read_order()
        if order:
            try:
                vol.arrange(order.get("pages", []), order.get("border", []))
            except (geosimg.GeosError, TypeError) as e:
                self.log(f"{ORDER}: {e} (files in alphabetical order)")
        vol.set_header_field(geosimg.OFF_BIG_SERIAL, self.serial)
        last = self.first + self.tracks * 256 - 1
        image = bytearray(geosimg.atr_offset(self.first))
        image[0:16] = geosimg.atr_header(last)
        image += vol.data
        with self.lock:
            self.image = image
            self.files = files
            self.known = known
            self.layout = vol.layout()
            self.dirty = False
            self.fresh = self.stale = False
            self.mtime = int(time.time())
        self.log(f"{self.filename}: {len(added)} files, {vol.free_count()} of {vol.usable()} blocks free "
                 f"(serial {self.serial}){': ' + ', '.join(added) if added else ''}")
        for s in skipped:
            self.log(f"  left out: {s}")

    def read_seen(self, pos, n):
        """GEOS read pos..pos+n of the image: the header among them, it has this build's view"""
        if pos < self.header + 256 and pos + n > self.header:
            self.fresh = True

    def write(self, pos, data):
        """GEOS writes (through FujiNet): returns the bytes written, or None if it can't. Written before GEOS read
        this build's header, or a header with another build's volume ID: stale (write_back keeps it aside)."""
        with self.lock:
            if not self.writable or pos < geosimg.atr_offset(self.first) or pos + len(data) > len(self.image):
                return None
            v = self.header + geosimg.OFF_BIG_VOLID
            if not self.fresh or (pos <= v and pos + len(data) >= v + 2
                                  and (data[v - pos] | data[v - pos + 1] << 8) != self.volid):
                self.stale = True
            self.image[pos:pos + len(data)] = data
            self.dirty = True
            self.lastwrite = time.monotonic()
            self.mtime = int(time.time())
        return len(data)

    def write_back(self):
        """GEOS's changes to the directory, if the disk is consistent; returns True when done (or nothing to do)."""
        with self.lock:
            if not self.dirty:
                return True
            if self.stale:
                return self.keep_aside()
            vol = self.volume()
            try:
                problems = vol.check()
            except geosimg.GeosError as e:
                problems = [str(e)]
            self.problems = problems
            if problems:
                return False        # in the middle of something: later
            names = {}
            try:
                for _, _, e in vol.entries():
                    name = geosimg.entry_name(e)
                    names[name] = vol.to_cvt(name)
            except geosimg.GeosError as e:
                self.log(f"can't read the disk back: {e}")
                return False
            saved, trashed, touched = [], [], set()
            for name, cvt in names.items():
                norm = entry_norm(cvt)
                old = self.known.get(name)
                if old and old[0] == norm:
                    continue
                data = is_plain(cvt)
                if old:                     # (where it was: a plain file stays one, a .cvt stays one)
                    fn = old[1]
                    if fn.lower().endswith(".cvt"):
                        data = None
                else:
                    fn = self.new_file_name(name, data is not None)
                with open(os.path.join(self.folder, fn), "wb") as f:
                    f.write(cvt if data is None else data)
                self.known[name] = (norm, fn)
                saved.append(f"{name} -> {fn}")
                touched.add(fn)
            for name in [n for n in self.known if n not in names]:
                fn = self.known.pop(name)[1]
                if self.trash(fn):
                    trashed.append(f"{name} ({fn})")
                    touched.add(fn)
            layout = vol.layout()
            if layout != self.layout:
                self.write_order(layout)
            now = {f[0]: f for f in self.scan()}
            # written by us: not a change to read in; only those (another change to the directory meanwhile stays one)
            files = [f for f in (self.files or []) if f[0] not in touched]
            files += [now[fn] for fn in touched if fn in now]
            self.files = sorted(files, key=lambda f: f[0].lower())
            self.dirty = False
        for x in saved:
            self.log(f"saved {x}")
        for x in trashed:
            self.log(f"deleted on the Atari, moved to {TRASH}/: {x}")
        return True

    def read_order(self):
        """The pages and border from ORDER, or None"""
        try:
            with open(os.path.join(self.folder, ORDER)) as f:
                order = json.load(f)
            if isinstance(order, dict) and isinstance(order.get("pages", []), list):
                return order
        except FileNotFoundError:
            return None
        except (OSError, ValueError) as e:
            self.log(f"{ORDER}: {e} (files in alphabetical order)")
        return None

    def write_order(self, layout):
        """The pages and border as GEOS left them, for the next build (a restart, the directory changed)"""
        tmp = os.path.join(self.folder, ORDER + ".tmp")
        try:
            with open(tmp, "w") as f:
                json.dump(layout, f, indent=1)
            os.replace(tmp, os.path.join(self.folder, ORDER))
            self.layout = layout
        except OSError as e:
            self.log(f"{ORDER}: {e}")

    def keep_aside(self):
        """GEOS wrote from an earlier view: nothing to the directory; the image as it left it into the trash, and drive
        B built again from the directory"""
        os.makedirs(os.path.join(self.folder, TRASH), exist_ok=True)
        fn = os.path.join(TRASH, f"drive-B-{time.strftime('%Y%m%d-%H%M%S')}.atr")
        with open(os.path.join(self.folder, fn), "wb") as f:
            f.write(self.image)
        self.log("GEOS wrote to drive B as it was before the directory changed (it hadn't opened drive B again):")
        self.log(f"  nothing saved to the directory; what GEOS wrote is in {fn} (geosimg.py extract gets a file off it)")
        self.log("  drive B is the directory again: open it again on the Atari")
        self.build()
        return True

    def new_file_name(self, name, plain=False):
        base = safe_name(name)
        taken = {fn.lower() for fn in os.listdir(self.folder)} | {fn.lower() for _, fn in self.known.values()}
        if plain:                           # GAME.XEX, GAME (2).XEX
            stem, ext = os.path.splitext(base)
            fn, n = base, 2
            while fn.lower() in taken or fn.lower().endswith(".cvt"):
                fn, n = f"{stem} ({n}){ext}", n + 1
            return fn
        fn, n = base + ".cvt", 2
        while fn.lower() in taken:
            fn, n = f"{base} ({n}).cvt", n + 1
        return fn

    def plain_files(self):
        """The directory's plain files, as FujiNet sees them beside the image."""
        with self.lock:
            files = self.files or []
        return [fn for fn, _, _ in files if plain_name(fn)]

    def trash(self, fn):
        src = os.path.join(self.folder, fn)
        if not os.path.isfile(src):
            return False
        os.makedirs(os.path.join(self.folder, TRASH), exist_ok=True)
        dst = os.path.join(self.folder, TRASH, fn)
        if os.path.exists(dst):
            stem, ext = os.path.splitext(fn)
            dst = os.path.join(self.folder, TRASH, f"{stem} {time.strftime('%Y%m%d-%H%M%S')}{ext}")
        os.replace(src, dst)
        return True

    def watch(self, every=0.5, settle=1.0, hold=3.0, stuck_after=STUCK):
        """GEOS's writes to the directory once it has stopped writing for `settle` seconds; the directory's changes read in
        once they stayed the same for `settle` seconds (make has finished) and GEOS hasn't written for `hold`.
        A disk GEOS left half-written (it wrote nothing more for stuck_after seconds, the check still failing) is
        reported once, the image kept aside; the directory is watched all along, its changes waiting (and said so)."""
        seen, since, stuck, told_stuck, told_folder = self.files, None, None, False, False
        while True:
            time.sleep(every)
            if self.dirty and time.monotonic() - self.lastwrite >= settle:
                if self.write_back():
                    seen, since, stuck, told_stuck, told_folder = self.files, None, None, False, False
                    continue
                if stuck is None:
                    stuck = time.monotonic()
                if not told_stuck and time.monotonic() - self.lastwrite >= stuck_after:
                    told_stuck = True
                    self.report_stuck()
            elif not self.dirty:
                stuck, told_stuck = None, False
            try:
                now = self.scan()
            except OSError as e:
                self.log(f"{self.folder}: {e}")
                continue
            if now != seen:
                seen, since = now, time.monotonic()
            elif since is not None and now != self.files and time.monotonic() - since >= settle:
                if not self.dirty and time.monotonic() - self.lastwrite >= hold:
                    self.build(now)
                    since, told_folder = None, False
                elif stuck is not None and not told_folder:
                    told_folder = True
                    self.log("the directory changed: drive B is built again once GEOS has finished writing to it")

    def report_stuck(self):
        """drive B left half-written: what's wrong, and the image as it is kept aside"""
        os.makedirs(os.path.join(self.folder, TRASH), exist_ok=True)
        fn = os.path.join(TRASH, f"drive-B-{time.strftime('%Y%m%d-%H%M%S')}-unfinished.atr")
        with self.lock:
            image, problems = bytes(self.image), list(self.problems)
        with open(os.path.join(self.folder, fn), "wb") as f:
            f.write(image)
        self.log(f"drive B has been half-written for over a minute (GEOS writes nothing more): not saved to the directory")
        for p in problems[:5]:
            self.log(f"  {p}")
        if len(problems) > 5:
            self.log(f"  ... and {len(problems) - 5} more")
        self.log(f"  the image as it is: {fn}")
        self.log("  if a GEOS program is still working (a dialog open), finish it; otherwise restarting geos-tnfsd")
        self.log("  builds drive B from the directory again (open drive B again on the Atari)")


class Session:
    def __init__(self):
        self.files = {}         # handle: [None (the image) or a plain file's path, position]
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
    """TNFS over UDP: one root directory with the disk image in it, and the directory's plain files."""

    def __init__(self, disk, log=print, verbose=False):
        self.disk, self.log, self.verbose = disk, log, verbose
        self.sessions = {}
        self.next_id = random.randrange(1, 0x10000)
        self.unknown = set()        # connections not known (from before a start without the state): told once

    # --- FujiNet's connections across a restart: saved when the server stops, taken up when it starts ---

    def save_state(self):
        """the connections and their open files (the image, or a plain file by name) with their positions"""
        state = {"next_id": self.next_id, "sessions": {}}
        for conn, s in self.sessions.items():
            files = {str(h): [None if t is None else os.path.basename(t), pos] for h, (t, pos) in s.files.items()}
            state["sessions"][str(conn)] = {"files": files, "next": s.next}
        try:
            with open(os.path.join(self.disk.folder, STATE), "w") as f:
                json.dump(state, f)
        except OSError as e:
            self.log(f"{STATE}: {e}")

    def load_state(self):
        """the connections saved when the server last stopped (then the file removed: used once)"""
        path = os.path.join(self.disk.folder, STATE)
        try:
            with open(path) as f:
                state = json.load(f)
            os.remove(path)
        except (OSError, ValueError):
            return
        for conn, saved in state.get("sessions", {}).items():
            s = Session()
            for h, (name, pos) in saved.get("files", {}).items():
                target = None if name is None else os.path.join(self.disk.folder, name)
                if target is None or os.path.isfile(target):
                    s.files[int(h)] = [target, pos]
            s.next = saved.get("next", 1)
            self.sessions[int(conn)] = s
        self.next_id = state.get("next_id", self.next_id)
        if self.sessions:
            self.log(f"FujiNet's connection{'s' if len(self.sessions) > 1 else ''} from before the restart taken up: "
                     "open drive B again on the Atari to see the disk as it is now")

    # --- the virtual file system: "/", "/<NAME>.ATR" and the directory's plain files ---

    def lookup(self, path):
        """"dir", "file" (the image), a plain file's path, or None"""
        p = path.strip("/")
        if p == "":
            return "dir"
        if p.upper() == self.disk.filename:
            return "file"
        for fn in self.disk.plain_files():
            if fn.lower() == p.lower():
                return os.path.join(self.disk.folder, fn)
        return None

    def entries(self, pattern=""):
        names = [self.disk.filename] + [fn for fn in self.disk.plain_files() if fn.upper() != self.disk.filename]
        return [n for n in names if not pattern or fnmatch.fnmatch(n.lower(), pattern.lower())]

    def size(self, target):
        """(size, mtime) of the image (None) or a plain file"""
        if target is None:
            with self.disk.lock:
                return len(self.disk.image), self.disk.mtime
        st = os.stat(target)
        return st.st_size, int(st.st_mtime)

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
            if conn not in self.unknown:
                self.unknown.add(conn)
                self.log(f"FujiNet's connection {conn:04x} is from before geos-tnfsd started: mount the disk again "
                         "(reboot the Atari)")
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
        if self.verbose:
            self.log(f"{conn:04x} #{seq} cmd {cmd:02x} {body[:12].hex()} -> {payload[:8].hex()}")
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
                kind = self.lookup(name)
                try:
                    size, mtime = self.size(None if kind == "file" else kind)
                except (OSError, TypeError):
                    size, mtime = 0, 0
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
            if kind == "dir":
                size, mtime = 0, disk.mtime
            else:
                try:
                    size, mtime = self.size(None if kind == "file" else kind)
                except OSError:
                    return bytes([ENOENT])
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
            s.files[h] = [None if kind == "file" else kind, 0]
            self.log(f"open {disk.filename if kind == 'file' else os.path.basename(kind)}")
            return bytes([OK, h])
        if cmd == READ:
            h, want = b[0], struct.unpack_from("<H", b, 1)[0]
            if h not in s.files:
                return bytes([EBADF])
            target, pos = s.files[h]
            if target is None:
                with disk.lock:
                    chunk = disk.image[pos:pos + min(want, MAX_READ)]
                    disk.read_seen(pos, len(chunk))
            else:
                try:
                    with open(target, "rb") as f:
                        f.seek(pos)
                        chunk = f.read(min(want, MAX_READ))
                except OSError:
                    return bytes([ENOENT])
            if not chunk:
                return bytes([EOF])
            s.files[h][1] = pos + len(chunk)
            return struct.pack("<BH", OK, len(chunk)) + chunk
        if cmd == WRITE:
            h, n = b[0], struct.unpack_from("<H", b, 1)[0]
            if h not in s.files:
                return bytes([EBADF])
            data = b[3:3 + n]
            target, pos = s.files[h]
            if target is None:
                done = disk.write(pos, data)
            elif not disk.writable:
                done = None
            else:                           # (FujiNet writing to a mounted .ATR of the directory's)
                try:
                    with open(target, "r+b") as f:
                        f.seek(pos)
                        done = f.write(data)
                except OSError:
                    done = None
            if done is None:
                return bytes([EROFS])
            s.files[h][1] += done
            return struct.pack("<BH", OK, done)
        if cmd == LSEEK:
            h, how, off = b[0], b[1], struct.unpack_from("<i", b, 2)[0]
            if h not in s.files:
                return bytes([EBADF])
            try:
                size = self.size(s.files[h][0])[0]
            except OSError:
                return bytes([ENOENT])
            base = {0: 0, 1: s.files[h][1], 2: size}.get(how)
            if base is None or base + off < 0:
                return bytes([EINVAL])
            s.files[h][1] = base + off
            return struct.pack("<BI", OK, s.files[h][1])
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
    p.add_argument("folder", metavar="DIRECTORY", help="the directory with the .cvt files")
    p.add_argument("--host", default="0.0.0.0")
    p.add_argument("--port", type=int, default=16384, help="TNFS's port (default %(default)s)")
    p.add_argument("--name", help="disk name and image name (default: the directory's name, BUILD for 'build')")
    p.add_argument("--tracks", type=int, default=geosimg.DEFAULT_TRACKS,
                   help="the GEOS driver's BIG_TRACKS (default %(default)s)")
    p.add_argument("--read-only", action="store_true", help="GEOS can't write to the disk (nothing written back)")
    p.add_argument("--verbose", action="store_true", help="log every TNFS request")
    args = p.parse_args(argv)
    folder = os.path.abspath(args.folder)
    if not os.path.isdir(folder):
        raise SystemExit(f"{folder}: not a directory")
    name = args.name or os.path.basename(folder.rstrip("/")) or "GEOS"
    name = "".join(c for c in name.upper() if c.isalnum() or c in "-_")[:16] or "GEOS"

    def log(msg):
        print(time.strftime("%H:%M:%S"), msg, flush=True)

    disk = Disk(folder, name, args.tracks, log=log, writable=not args.read_only)
    threading.Thread(target=disk.watch, daemon=True).start()
    server = Server(disk, log, args.verbose)
    server.load_state()
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(0))      # (kill: stopped as Ctrl+C does)
    try:
        server.serve(args.host, args.port)
    except KeyboardInterrupt:
        pass
    finally:
        server.save_state()


if __name__ == "__main__":
    main()
