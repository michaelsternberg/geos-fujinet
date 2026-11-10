#!/usr/bin/python3
"""Play recorded chunks (record.py) to the FujiNet Terminal in atari800 + FujiNet-PC, and compare its screen copy
after each with the PC build's (build/emu, make): a difference is the Atari running emu.c otherwise than the PC
does (cc65 has miscompiled it: README.md).

    playback.py CHUNKDIR OUTDIR [--gap 10] [--adm] [--port 6514] [--hsio 8] [--instance 10]

A TCP server here sends CHUNKDIR/*.bin to the terminal, one each GAP seconds, more for a long chunk (a second per
800 bytes: the Atari draws about 1,400 characters a second); the memory is dumped 3 s before the next chunk. An
accordion of line inserts or a full screen of short sequences may want a larger GAP. The terminal connects to it with "tcp 127.0.0.1:PORT"
and is in VT100 (--adm: switched to ADM-3A from its menu first). OUTDIR gets run_app.py's screens, logs and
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


def main():
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    p.add_argument("chunks")
    p.add_argument("out")
    p.add_argument("--gap", type=float, default=10)
    p.add_argument("--adm", action="store_true")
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
    if a.adm:                           # an empty first chunk: time to choose ADM-3A from the menu
        empty = os.path.join(out, "empty.bin")
        open(empty, "wb").close()
        sent = [empty] + files

    # the keys: RETURN for the connect dialog, the devicespec, RETURN; a key every 0.5 s (run_app.py --press)
    text = f"tcp 127.0.0.1:{a.port}"
    press = ["30:13"] + [f"{33 + 0.5 * i:.1f}:{ord(ch)}" for i, ch in enumerate(text)]
    ret = 33 + 0.5 * len(text)
    press.append(f"{ret:.1f}:13")
    start = ret + 1.5                   # (about when the connection is made, and the first chunk sent)
    click = []
    if a.adm:                           # OPTION+M, "terminal", its first item (the other emulation)
        press.append(f"{start + 1:.1f}:{ord('m') | 0x80}")
        click = [f"{start + 2:.1f}:55,6", f"{start + 3:.1f}:60,20"]
    at, t = [], 0.0                     # each chunk's time after the first, and the dumps'
    for f in sent:
        at.append(t)
        t += max(a.gap, 4 + os.path.getsize(f) / 800)
    times = [int(start + t - 3) for t in at[1:] + [t]]

    ready = threading.Event()
    threading.Thread(target=serve, args=(a.port, sent, at, ready), daemon=True).start()
    ready.wait()
    run = [sys.executable, os.path.join(HERE, "..", "run_app.py"), os.path.join(APPS, "build", "atari", "term.cvt"),
           "--hsio", str(a.hsio), "--instance", str(a.instance), "--keep", out, "--mem",
           "--at", *map(str, times), "--press", *press] + (["--click", *click] if click else [])
    r = subprocess.run(run, capture_output=True, text=True)
    if r.returncode:
        sys.exit(r.stdout[-2000:] + r.stderr[-2000:])

    subprocess.run([emu, out, *sent], env=dict(os.environ, ADM="1" if a.adm else "0"), check=True,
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
