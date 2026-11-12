#!/usr/bin/python3
"""Is an N: connection 8-bit clean? Every byte value both ways, over tcp and telnet, in atari800 + FujiNet-PC.

    tests/run_netclean.py [--keep DIR] [--modes tcp telnet] [--port 6518]

tests/netclean (built here for each devicespec, run as DESK TOP) reads what a server here sends into memory, then
sends the same pattern back: every byte value, then FF FF, 0D 00, 0D 0A, 0D 0D, 00 00, XON, XOFF, LF CR, then every
value backwards. The server for telnet is a well-behaved telnet peer: it offers BINARY both ways, answers FujiNet's
negotiation (BINARY yes, the rest no), doubles $FF in what it sends and undoes it in what it gets. The bytes are
compared both ways, the first difference shown, and telnet's negotiation listed.
"""

import argparse
import os
import socket
import subprocess
import sys
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
APPS = os.path.abspath(os.path.join(HERE, "..", "..", "..", "apps"))
AWKWARD = bytes([0xff, 0xff, 0x0d, 0x00, 0x0d, 0x0a, 0x0d, 0x0d, 0x00, 0x00, 0x11, 0x13, 0x0a, 0x0d])
PATTERN = bytes(range(256)) + AWKWARD + bytes(range(255, -1, -1))
IAC, DONT, DO, WONT, WILL, SB, SE = 255, 254, 253, 252, 251, 250, 240
BINARY = 0
NAMES = {DONT: "DONT", DO: "DO", WONT: "WONT", WILL: "WILL"}
OPTS = {0: "BINARY", 1: "ECHO", 3: "SGA", 24: "TTYPE", 31: "NAWS", 32: "TSPEED", 33: "LFLOW", 34: "LINEMODE",
        35: "XDISPLOC", 36: "ENVIRON", 39: "NEW-ENVIRON"}


def build(url, out):
    t = os.path.join(APPS, "transport", "atari")
    subprocess.run(["cl65", "-t", "geos-cbm", "-O", "-I", os.path.join(APPS, "common"), "-I", t,
                    f'-DURL="{url}"', "-o", out, os.path.join(HERE, "netclean", "netclean.grc"),
                    os.path.join(HERE, "netclean", "netclean.c"), os.path.join(t, "transport.c"),
                    os.path.join(t, "sio.s"), os.path.join(APPS, "build", "atari", "common.lib"),
                    os.path.join(APPS, "common", "memset.s")], check=True, cwd=os.path.dirname(out))
    for f in os.listdir(os.path.dirname(out)):
        if f.endswith(".o"):
            os.remove(os.path.join(os.path.dirname(out), f))


class Server(threading.Thread):
    """one connection: the pattern sent after a moment, everything received kept (telnet: as a telnet peer)"""

    def __init__(self, port, telnet):
        super().__init__(daemon=True)
        self.port, self.telnet = port, telnet
        self.raw, self.data, self.log = b"", b"", []
        self.sock = socket.socket()
        self.sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        self.sock.bind(("127.0.0.1", port))
        self.sock.listen(1)

    def decode(self, c):
        """telnet: what's in self.raw as data and commands (answered), from where it's got to"""
        i, data = 0, bytearray()
        while i < len(self.raw):
            b = self.raw[i]
            if b != IAC:
                data.append(b)
                i += 1
                continue
            if i + 1 >= len(self.raw):
                break
            cmd = self.raw[i + 1]
            if cmd == IAC:
                data.append(IAC)
                i += 2
            elif cmd in NAMES:
                if i + 2 >= len(self.raw):
                    break
                opt = self.raw[i + 2]
                self.log.append(f"FujiNet: {NAMES[cmd]} {OPTS.get(opt, opt)}")
                if (cmd, opt) not in self.answered:
                    self.answered.add((cmd, opt))
                    if cmd == DO:
                        ans = WILL if opt == BINARY else WONT
                    elif cmd == WILL:
                        ans = DO if opt == BINARY else DONT
                    else:
                        ans = None
                    if ans and (ans, opt) not in self.sent:
                        self.sent.add((ans, opt))
                        c.sendall(bytes([IAC, ans, opt]))
                        self.log.append(f"server:  {NAMES[ans]} {OPTS.get(opt, opt)}")
                i += 3
            elif cmd == SB:
                j = self.raw.find(bytes([IAC, SE]), i)
                if j < 0:
                    break
                self.log.append(f"FujiNet: SB {OPTS.get(self.raw[i + 2], self.raw[i + 2])} ... SE")
                i = j + 2
            else:
                self.log.append(f"FujiNet: command {cmd}")
                i += 2
        return bytes(data), i

    def run(self):
        c, _ = self.sock.accept()
        c.settimeout(0.1)
        self.answered, self.sent = set(), set()
        if self.telnet:
            c.sendall(bytes([IAC, WILL, BINARY, IAC, DO, BINARY]))
            self.sent |= {(WILL, BINARY), (DO, BINARY)}
            self.log.append("server:  WILL BINARY, DO BINARY")
        start, sent, done = time.time(), False, 0
        while time.time() - start < 90:
            try:
                d = c.recv(4096)
                if not d:
                    break
                self.raw += d
            except socket.timeout:
                pass
            if self.telnet:
                self.log = []           # (decoded again from the start: the commands listed once)
                data, used = self.decode(c)
                self.data = data
            else:
                self.data = self.raw
            if not sent and time.time() - start > 2:
                sent = True
                c.sendall(PATTERN.replace(b"\xff", b"\xff\xff") if self.telnet else PATTERN)
        c.close()
        self.sock.close()


def compare(what, got, want):
    if got == want:
        return f"{what}: clean ({len(got)} bytes as sent)"
    n = next((i for i in range(min(len(got), len(want))) if got[i] != want[i]), min(len(got), len(want)))
    return (f"{what}: NOT clean: {len(got)} bytes for {len(want)}; first difference at {n}: "
            f"sent {want[n:n + 8].hex(' ')}, got {got[n:n + 8].hex(' ')}")


def main():
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    p.add_argument("--keep", help="keep the builds, disks, screens and logs here")
    p.add_argument("--modes", nargs="*", default=["tcp", "telnet"])
    p.add_argument("--port", type=int, default=6518)
    p.add_argument("--instance", type=int, default=10)
    args = p.parse_args()
    work = os.path.abspath(args.keep or "/tmp/netclean")
    os.makedirs(work, exist_ok=True)
    for mode in args.modes:
        d = os.path.join(work, mode)
        os.makedirs(d, exist_ok=True)
        cvt = os.path.join(d, "netclean.cvt")
        build(f"N:{mode.upper()}://127.0.0.1:{args.port}/", cvt)
        srv = Server(args.port, mode == "telnet")
        srv.start()
        subprocess.run([sys.executable, os.path.join(HERE, "run_app.py"), cvt, "--hsio", "8", "--instance",
                        str(args.instance), "--at", "75", "--mem", "--keep", os.path.join(d, "run")],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        srv.join(5)
        mem = open(os.path.join(d, "run", "screen-mem75.0.bin"), "rb").read()
        got = mem[0x7f00] | mem[0x7f01] << 8
        print(f"== {mode}: open {mem[0x7f03]}, write {mem[0x7f04]}, done {mem[0x7f02] == 0xa5}")
        print("  " + compare("server -> Atari", mem[0x6000:0x6000 + got], PATTERN))
        print("  " + compare("Atari -> server", srv.data, PATTERN))
        for line in srv.log:
            print("    " + line)


if __name__ == "__main__":
    main()
