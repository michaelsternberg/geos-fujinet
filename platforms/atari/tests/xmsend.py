#!/usr/bin/python3
"""An XMODEM sender for testing the FujiNet Terminal's download: one connection, one file.

    tests/xmsend.py FILE [--host 127.0.0.1] [--port 6517] [--telnet] [--1k] [--checksum-only] [--corrupt N] [--log LOG]

(--host 0.0.0.0 for a real Atari's FujiNet on the network to reach it: a phone book entry, telnet or TCP, to this
PC's address and the port; --telnet for a telnet entry.)

It says "Start XMODEM receive now" and waits (up to a minute) for the receiver's C (CRC-16) or NAK (checksum);
--checksum-only ignores C, as an old sender should; --old takes any byte (C too) for "go" and sends checksums, as
some old senders do. Blocks of 128 bytes (SOH), or 1024 (STX) with --1k, the last
padded with ^Z; --corrupt N sends block N wrong once (a byte of its data changed), to see it NAKed and sent again.
--telnet doubles $FF (a telnet peer's data); --crnul puts a NUL after each CR, as a telnet peer that took FujiNet's
refusal of BINARY at its word would (telnet's text mode). The log has what the receiver said.
"""

import argparse
import socket
import sys
import time

SOH, STX, EOT, ACK, NAK, CAN, SUB = 1, 2, 4, 6, 0x15, 0x18, 0x1a


def crc16(data):
    crc = 0
    for b in data:
        crc ^= b << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) if crc & 0x8000 else crc << 1
            crc &= 0xffff
    return crc


def main():
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    p.add_argument("file")
    p.add_argument("--host", default="127.0.0.1")
    p.add_argument("--port", type=int, default=6517)
    p.add_argument("--telnet", action="store_true")
    p.add_argument("--1k", dest="k1", action="store_true")
    p.add_argument("--checksum-only", action="store_true")
    p.add_argument("--old", action="store_true")
    p.add_argument("--crnul", action="store_true")
    p.add_argument("--corrupt", type=int, default=0)
    p.add_argument("--log", default="/dev/stdout")
    a = p.parse_args()
    data = open(a.file, "rb").read()
    log = open(a.log, "w")
    say = lambda s: (log.write(f"{time.time() - t0:7.2f} {s}\n"), log.flush())

    s = socket.socket()
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    s.bind((a.host, a.port))
    s.listen(1)
    c, _ = s.accept()
    t0 = time.time()
    c.settimeout(0.1)

    def send(b):
        if a.crnul:
            b = b.replace(b"\r", b"\r\0")
        c.sendall(b.replace(b"\xff", b"\xff\xff") if a.telnet else b)

    def get(timeout):
        end = time.time() + timeout
        while time.time() < end:
            try:
                d = c.recv(1)
                if not d:
                    raise SystemExit(say("the receiver closed the connection") or 1)
                return d[0]
            except socket.timeout:
                pass
        return None

    send(b"XMODEM test sender: " + str(len(data)).encode() + b" bytes.\r\nStart XMODEM receive now.\r\n")
    crc = None
    end = time.time() + 60
    while crc is None and time.time() < end:
        b = get(1)
        if a.old and b is not None:
            crc = False
        elif b == ord("C") and not a.checksum_only:
            crc = True
        elif b == NAK:
            crc = False
    if crc is None:
        return say("the receiver didn't start")
    say(f"start: {'C (CRC)' if crc else 'NAK (checksum)'}")
    size = 1024 if a.k1 else 128
    blocks = [data[i:i + size] for i in range(0, len(data), size)] or [b""]
    n, tries, corrupted = 0, 0, False
    while n < len(blocks):
        num = (n + 1) & 0xff
        body = blocks[n].ljust(size, bytes([SUB]))
        check = crc16(body).to_bytes(2, "big") if crc else bytes([sum(body) & 0xff])
        if a.corrupt == n + 1 and not corrupted:
            corrupted = True
            body = bytes([body[0] ^ 0x55]) + body[1:]
            say(f"block {n + 1} sent wrong on purpose")
        send(bytes([STX if size == 1024 else SOH, num, 255 - num]) + body + check)
        r = get(10)
        if r == ACK:
            n, tries = n + 1, 0
            continue
        say(f"block {n + 1}: {'NAK' if r == NAK else 'C' if r == ord('C') else 'CAN' if r == CAN else r}")
        if r == CAN:
            return say("the receiver cancelled")
        tries += 1
        if tries > 10:
            return say("too many errors")
    for _ in range(10):
        send(bytes([EOT]))
        r = get(5)
        if r == ACK:
            break
    say(f"done: {len(blocks)} blocks, EOT {'ACKed' if r == ACK else 'not ACKed'}")
    time.sleep(3)
    c.close()


if __name__ == "__main__":
    main()
