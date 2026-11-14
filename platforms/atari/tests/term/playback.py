#!/usr/bin/python3
"""Play recorded chunks (record.py) to the FujiNet Terminal in atari800 + FujiNet-PC, and compare its screen copy
after each with the PC build's (build/emu, make): a difference is the Atari running emu.c otherwise than the PC
does (cc65 has miscompiled it: README.md).

    playback.py CHUNKDIR OUTDIR [--gap 10] [--adm | --ansi] [--book] [--lang pl] [--port 6514] [--hsio 8]
                [--instance 10]

A TCP server here sends CHUNKDIR/*.bin to the terminal, one each GAP seconds, more for a long chunk (a second per
800 bytes: the Atari draws about 1,400 characters a second); the memory is dumped 3 s before the next chunk. An
accordion of line inserts or a full screen of short sequences may want a larger GAP. The disk has a Phone Book of
one entry, tcp to 127.0.0.1:PORT, connected to from the phone book (RETURN, RETURN), in VT100. --adm: switched to
ADM-3A in the options dialog first; --ansi: VT100 with the ANSI character set (IBM PC code page 437), chosen in the
options dialog, or with --book the entry's own. --lang: a Terminal Prefs with that language (its letters aren't
the PC build's: compare by the picture, render.py). OUTDIR gets run_app.py's screens, logs and
memory dumps, build/emu's nNN.scr, and the differences are printed. Needs apps/build/atari/term.cvt (make term).
"""
import argparse
import glob
import os
import socket
import subprocess
import sys
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
APPS = os.path.join(HERE, "..", "..", "..", "..", "apps")
sys.path.insert(0, HERE)
import screens  # noqa: E402


def serve(port, files, at, ready):
    s = socket.socket()
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    s.bind(("127.0.0.1", port))
    s.listen(1)
    ready.set()
    c, _ = s.accept()
    t0 = time.time()
    for f, t in zip(files, at):
        time.sleep(max(0, t0 + t - time.time()))
        c.sendall(open(f, "rb").read())
    c.settimeout(None)
    try:
        while c.recv(100):             # (what the terminal sends: its replies)
            pass
    except OSError:
        pass


def phone_book(out, port, ansi):
    """a Phone Book (apps/term/pb.c, term.h's pb_entry_t) of one entry, tcp to the server here: OUT/phonebook.cvt"""
    head = bytearray(160)
    head[0:6] = b"FTPB\x01\x01"                 # (version 1, one entry)
    e = bytearray(160)
    e[0:9] = b"ANSI test" if ansi else b"VT100 tst"
    e[17] = 4                                   # K_TCP
    host = f"127.0.0.1:{port}".encode()
    e[18:18 + len(host)] = host
    e[127] = 1                                  # E_VT100
    e[129:141] = bytes([2, 0, 0, 0, 0, 0, 0, 1, 0, 9, 10, 4])     # opts_t: version 2, wrap, GEOS's colours
    e[159] = 1 if ansi else 0                   # charset: CS_IBM
    return data_file(out, "Phone Book", b"FujiTerm Book V1.0", bytes(head + e))


def data_file(out, name, cls, data):
    """a GEOS data file (sequential) of that class: OUT/<name>.cvt"""
    ent = bytearray(254)
    ent[0] = 0x83
    ent[3:19] = name.encode().ljust(16, b"\xa0")
    ent[21], ent[22] = 0, 3                     # sequential, a data file
    ent[28:30] = ((len(data) + 253) // 254 + 1).to_bytes(2, "little")
    ent[30:58] = b"SEQ formatted GEOS file V1.0"
    hdr = bytearray(254)
    hdr[0:3] = bytes([3, 21, 0x80 | 63])
    hdr[66], hdr[67], hdr[68] = 0x83, 3, 0
    hdr[75:75 + len(cls)] = cls
    path = os.path.join(out, name.replace(" ", "_") + ".cvt")
    open(path, "wb").write(bytes(ent) + bytes(hdr) + data)
    return path


def main():
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    p.add_argument("chunks")
    p.add_argument("out")
    p.add_argument("--gap", type=float, default=10)
    p.add_argument("--adm", action="store_true")
    p.add_argument("--ansi", action="store_true")
    p.add_argument("--book", action="store_true")
    p.add_argument("--lang")
    p.add_argument("--port", type=int, default=6514)
    p.add_argument("--hsio", type=int, default=8)
    p.add_argument("--instance", type=int, default=10)
    a = p.parse_args()

    files = sorted(glob.glob(os.path.join(a.chunks, "*.bin")))
    if not files:
        sys.exit(f"no chunks in {a.chunks}")
    out = os.path.abspath(a.out)
    os.makedirs(out, exist_ok=True)
    emu = os.path.join(HERE, "build", "emu")
    subprocess.run(["make", "-s", "-C", HERE], check=True)
    sent = files
    switch = a.adm or (a.ansi and not a.book)
    if switch:                          # an empty first chunk: time to choose ADM-3A or ANSI in the options dialog
        empty = os.path.join(out, "empty.bin")
        open(empty, "wb").close()
        sent = [empty] + files

    # a Phone Book of one entry, tcp to the server here (VT100; ANSI with --ansi --book); RETURN for the phone book,
    # RETURN to connect (run_app.py --press)
    extra = [phone_book(out, a.port, a.ansi and a.book)]
    press = ["30:13", "33:13"]
    start = 34.5                        # (about when the connection is made, and the first chunk sent)
    if a.lang:
        extra.append(data_file(out, "Terminal Prefs", b"FujiTerm Prefs V1.0",
                               bytes([2, 0, 0, 0, 0, 0, 0, 1, 0, 9, 10, 4]) + a.lang.encode()[:2]))
    click = []
    if switch:                          # OPTION+M, terminal -> options..., then the emulation's box twice (VT100 ->
        press.append(f"{start + 1:.1f}:{ord('m') | 0x80}")     # ATASCII -> ADM-3A) or the character set's, OK
        click = [f"{start + 2:.1f}:55,6", f"{start + 3:.1f}:60,20"]
        if a.adm:
            click += [f"{start + 9:.1f}:180,28", f"{start + 10:.1f}:180,28"]
        else:
            click += [f"{start + 9:.1f}:250,28"]
        click.append(f"{start + 12:.1f}:52,178")
    at, t = [], 0.0                     # each chunk's time after the first, and the dumps'
    for f in sent:
        at.append(t)
        t += 18 if f == sent[0] and switch else max(a.gap, 4 + os.path.getsize(f) / 800)   # (the dialog: slow to draw)
    times = [int(start + t - 3) for t in at[1:] + [t]]

    ready = threading.Event()
    threading.Thread(target=serve, args=(a.port, sent, at, ready), daemon=True).start()
    ready.wait()
    run = [sys.executable, os.path.join(HERE, "..", "run_app.py"), os.path.join(APPS, "build", "atari", "term.cvt"),
           "--hsio", str(a.hsio), "--instance", str(a.instance), "--keep", out, "--mem",
           "--at", *map(str, times), "--press", *press] + (["--click", *click] if click else []) + \
          (["--extra", *extra] if extra else [])
    r = subprocess.run(run, capture_output=True, text=True)
    if r.returncode:
        sys.exit(r.stdout[-2000:] + r.stderr[-2000:])

    subprocess.run([emu, out, *sent], env=dict(os.environ, ADM="1" if a.adm else "0", CS="1" if a.ansi else "0"), check=True,
                   stderr=subprocess.DEVNULL)
    lbl = screens.labels(os.path.join(APPS, "build", "atari", "term.lbl"))
    bad = 0
    for i, t in enumerate(times):
        mem = os.path.join(out, f"screen-mem{float(t)}.bin")
        if not os.path.exists(mem):
            print(f"screen {i}: no memory dump at {t} s")
            bad += 1
            continue
        target, tc = screens.from_mem(mem, lbl)
        native, nc = screens.from_scr(os.path.join(out, f"n{i:02d}.scr"))
        diff = [r for r in range(24) if target[r] != native[r]]
        ok = not diff and tc == nc
        print(f"screen {i} ({os.path.basename(sent[i])}): {'same' if ok else 'DIFFERS'}, cursor Atari {tc} PC {nc}")
        for r in diff[:6]:
            print(f"  row {r:2} Atari |{''.join(screens.cell(x, y) for x, y in zip(*target[r]))}|")
            print(f"         PC    |{''.join(screens.cell(x, y) for x, y in zip(*native[r]))}|")
        bad += not ok
    print(f"{len(times) - bad} of {len(times)} screens the same")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
