#!/usr/bin/python3
"""An XMODEM receiver for testing the FujiNet Terminal's upload (terminal -> send file): one connection, one file.

    tests/xmrecv.py OUT [--host 127.0.0.1] [--port 6517] [--telnet] [--checksum-only] [--no-1k] [--nak N]
                    [--nak-eot] [--expect FILE] [--log LOG]

(--host 0.0.0.0 for a real Atari's FujiNet on the network to reach it: a phone book entry, telnet or TCP, to this
PC's address and the port; --telnet for a telnet entry.)

It says "Start XMODEM send now" and asks for the file, C (CRC-16) every 3 seconds for a minute, or NAK with
--checksum-only (an old receiver). Blocks of 128 (SOH) or 1024 (STX) are taken, unless --no-1k (a receiver without
1K: an STX block is NAKed, as garbage would be); --nak N NAKs block N once, as if it came wrong; --nak-eot NAKs the
first EOT, as some receivers do. The file, its ^Z padding taken off, goes to OUT; --expect compares it with what
was sent (the padding can't be told from a file's own ^Zs at its end, so those are taken off both). --telnet: a
telnet peer's data ($FF doubled: undone).
"""

import argparse
import socket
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
    p.add_argument("out")
    p.add_argument("--host", default="127.0.0.1")
    p.add_argument("--port", type=int, default=6517)
    p.add_argument("--telnet", action="store_true")
    p.add_argument("--checksum-only", action="store_true")
    p.add_argument("--no-1k", dest="no1k", action="store_true")
    p.add_argument("--nak", type=int, default=0)
    p.add_argument("--nak-eot", action="store_true")
    p.add_argument("--expect")
    p.add_argument("--log", default="/dev/stdout")
    a = p.parse_args()
    log = open(a.log, "w")
    t0 = time.time()
    say = lambda s: (log.write(f"{time.time() - t0:7.2f} {s}\n"), log.flush())

    s = socket.socket()
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    s.bind((a.host, a.port))
    s.listen(1)
    c, _ = s.accept()
    t0 = time.time()
    c.settimeout(0.1)
    pending = bytearray()

    def get(timeout):
        end = time.time() + timeout
        while time.time() < end:
            if pending and not (a.telnet and pending[0] == 0xff and len(pending) < 2):
                b = pending.pop(0)
                if a.telnet and b == 0xff:
                    pending.pop(0)          # (IAC IAC: one $FF)
                return b
            try:
                d = c.recv(4096)
                if not d:
                    raise SystemExit(say("the sender closed the connection") or 1)
                pending.extend(d)
            except socket.timeout:
                pass
        return None

    def send(b):
        c.sendall(bytes([b]))

    def drain():
        while get(0.5) is not None:
            pass

    c.sendall(b"XMODEM test receiver.\r\nStart XMODEM send now.\r\n")
    crc = not a.checksum_only
    data, expect, naked, eot_naked, first = bytearray(), 1, False, False, None
    tries = 0
    while True:
        if first is None:               # (asking: every 3 s, up to a minute)
            if tries == 20:
                return say("the sender didn't start")
            tries += 1
            send(ord("C") if crc else NAK)
            b = get(3)
            if b is None:
                continue
            first = b
        else:
            b = get(10)
        if b is None:
            say(f"block {expect}: nothing came (NAK)")
            send(NAK)
            continue
        if b == EOT:
            if a.nak_eot and not eot_naked:
                eot_naked = True
                say("EOT: NAKed once on purpose")
                send(NAK)
                continue
            send(ACK)
            say("EOT: ACKed")
            break
        if b == CAN:
            return say("the sender cancelled")
        if b not in (SOH, STX):
            say(f"garbage {b:02x}")
            continue
        size = 1024 if b == STX else 128
        body = bytearray()
        for _ in range(2 + size + (2 if crc else 1)):
            x = get(2)
            if x is None:
                break
            body.append(x)
        if b == STX and a.no1k:
            say(f"block {expect}: 1K (STX), NAKed (no 1K here)")
            drain()
            send(NAK)
            continue
        if len(body) < 2 + size + (2 if crc else 1):
            say(f"block {expect}: short ({len(body)} bytes)")
            drain()
            send(NAK)
            continue
        num, inv, blk = body[0], body[1], bytes(body[2:2 + size])
        if crc:
            good = int.from_bytes(body[2 + size:], "big") == crc16(blk)
        else:
            good = body[2 + size] == sum(blk) & 0xff
        if num != 255 - inv or not good:
            say(f"block {expect}: bad ({'number' if num != 255 - inv else 'check'}), NAKed")
            drain()
            send(NAK)
            continue
        if num == (expect - 1) & 0xff:
            say(f"block {num}: again, ACKed")
            send(ACK)
            continue
        if num != expect & 0xff:
            say(f"block {num}: out of order (expected {expect & 0xff})")
            c.sendall(bytes([CAN, CAN, CAN]))
            return
        if a.nak == expect and not naked:
            naked = True
            say(f"block {expect}: NAKed once on purpose")
            send(NAK)
            continue
        data += blk
        say(f"block {expect}: {size} bytes ({'CRC' if crc else 'checksum'})")
        expect += 1
        send(ACK)
    data = bytes(data).rstrip(bytes([SUB]))
    open(a.out, "wb").write(data)
    say(f"done: {len(data)} bytes to {a.out}")
    if a.expect:
        want = open(a.expect, "rb").read().rstrip(bytes([SUB]))
        say("the same as " + a.expect if data == want else
            f"DIFFERENT from {a.expect}: {len(data)} bytes for {len(want)}, first difference at "
            f"{next((i for i in range(min(len(data), len(want))) if data[i] != want[i]), min(len(data), len(want)))}")
    time.sleep(3)
    c.close()


if __name__ == "__main__":
    main()
