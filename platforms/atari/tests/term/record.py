#!/usr/bin/python3
"""Record what a program sends to a VT100, a chunk per key: for playback.py.

    record.py OUTDIR KEY... -- COMMAND...
        e.g. record.py /tmp/vt1 '1\\r' '\\r' '\\r' -- vttest

COMMAND runs on an 80x24 pty with TERM=vt100 (vt100 answers to ESC [ c and ESC [ 6 n). What it sends before the
first KEY is OUTDIR/00.bin, then after each KEY (Python escapes: \\r, \\x1b...) the next one. Each key waits 1.5 s.
"""
import fcntl
import os
import pty
import select
import struct
import sys
import termios
import time


def main():
    if "--" not in sys.argv or len(sys.argv) < 4:
        sys.exit(__doc__)
    i = sys.argv.index("--")
    outdir, keys, cmd = sys.argv[1], sys.argv[2:i], sys.argv[i + 1:]
    os.makedirs(outdir, exist_ok=True)
    pid, fd = pty.fork()
    if pid == 0:
        os.environ["TERM"] = "vt100"
        os.execvp(cmd[0], cmd)
    fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack("HHHH", 24, 80, 0, 0))

    def pump(t):
        buf = b""
        end = time.time() + t
        while time.time() < end:
            r, _, _ = select.select([fd], [], [], 0.05)
            if r:
                try:
                    d = os.read(fd, 4096)
                except OSError:
                    break
                buf += d
                if b"\x1b[c" in d or b"\x1b[0c" in d:
                    os.write(fd, b"\x1b[?1;0c")
                if b"\x1b[6n" in d:
                    os.write(fd, b"\x1b[1;1R")
        return buf

    chunks = [pump(1.5)]
    for k in keys:
        os.write(fd, k.encode().decode("unicode_escape").encode("latin-1"))
        chunks.append(pump(1.5))
    for n, c in enumerate(chunks):
        open(os.path.join(outdir, "%02d.bin" % n), "wb").write(c)
    print(len(chunks), "chunks:", [len(c) for c in chunks])
    os.kill(pid, 9)


if __name__ == "__main__":
    main()
