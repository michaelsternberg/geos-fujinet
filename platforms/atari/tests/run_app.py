#!/usr/bin/python3
"""Run a GEOS app (.cvt) in atari800 + FujiNet-PC as DESK TOP of a big SIO disk, with screenshots.

    tests/run_app.py ../../apps/build/atari/headlines.cvt --at 40 60 [--hsio 3] [--instance 8] [--keep DIR]
        --press 70:17 72:13      keys at given seconds (17 down, 16 up, 13 RETURN, or a character)
        --click 80:96,112        a click (96,112 is YES/OK in GEOS's standard dialog box)
        --printer                FujiNet-PC's printer an Epson 80; its PDF to DIR/paper.pdf at the end

The app is renamed DESK TOP on the disk (as syn-ack-wire's tools/run-geos.sh does), so GEOS starts straight into it.
Uses geos-atari (GEOS_ATARI, default ../../../geos-atari from here): its `make bigsio`, tools/mkbigatr.py and
tools/emushot.py. Start the apps' server for Headlines, Weather and the Store: python3 server/serve.py --port 8089.
"""

import argparse
import os
import shutil
import subprocess
import sys
import tempfile
import time
import urllib.error
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
GEOS_ATARI = os.path.abspath(os.environ.get("GEOS_ATARI", os.path.join(HERE, "..", "..", "..", "..", "geos-atari")))
sys.path.insert(0, os.path.join(GEOS_ATARI, "tools"))
import emushot  # noqa: E402

BUILD = os.path.join(GEOS_ATARI, "build", "atari_130_bigsio")
XEX = os.path.join(BUILD, "GEOS_BIGSIO.XEX")


def as_desktop(cvt, out):
    d = bytearray(open(cvt, "rb").read())
    d[3:19] = b"DESK TOP".ljust(16, b"\xa0")
    open(out, "wb").write(d)


def main():
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    p.add_argument("cvt")
    p.add_argument("--at", type=float, nargs="+", default=[45])
    p.add_argument("--hsio", type=int, default=3)
    p.add_argument("--instance", type=int, default=8)
    p.add_argument("--keep", help="keep the disk, screens and logs here")
    p.add_argument("--extra", nargs="*", default=[], help="more .cvt files for the disk")
    p.add_argument("--disk2", help="a big GEOS disk (.atr) in D2:, GEOS's drive B (written back)")
    p.add_argument("--click", nargs="*", default=[], help="SECONDS:X,Y, a mouse click for GEOS at that point")
    p.add_argument("--mem", action="store_true", help="save the memory at each time too")
    p.add_argument("--printer", action="store_true", help="FujiNet-PC's printer an Epson 80, its PDF to the work dir")
    p.add_argument("--keys", nargs="*", default=[], help="FRAME:monitor command (e.g. 2600:C 02FC 21)")
    p.add_argument("--press", nargs="*", default=[],
                   help="SECONDS:KEY, a key for GEOS (its keyboard queue): a number (13 RETURN, 17 down, 16 up) "
                        "or a character")
    args = p.parse_args()
    work = args.keep or tempfile.mkdtemp(prefix="runapp.")
    os.makedirs(work, exist_ok=True)
    desk = os.path.join(work, "desktop.cvt")
    as_desktop(args.cvt, desk)
    disk = os.path.join(work, "app.atr")
    subprocess.run([sys.executable, os.path.join(GEOS_ATARI, "tools", "mkbigatr.py"), "--xex", XEX, "-o", disk, desk]
                   + args.extra, check=True, stdout=subprocess.DEVNULL)
    extra = {}
    for k in args.keys:
        frame, cmd = k.split(":", 1)
        extra.setdefault(int(frame), []).append(cmd)
    labels = {}
    for ln in open(os.path.join(BUILD, "kernal", "kernal.lbl")):
        f = ln.split()
        if len(f) == 3:
            labels[f[2].lstrip(".")] = int(f[1], 16)
    for k in args.press:
        sec, key = k.split(":", 1)
        code = int(key) if key.isdigit() else ord(key)
        extra.setdefault(int(float(sec) * 50), []).extend([
            f"C {labels['KbdQueue']:04X} {code:02X}", f"C {labels['KbdQueHead']:04X} 00",
            f"C {labels['KbdQueTail']:04X} 01", "C 39 80"])
    for c in args.click:
        sec, xy = c.split(":", 1)
        x, y = (int(v) for v in xy.split(","))
        extra.setdefault(int(float(sec) * 50), []).extend([
            f"C 3A {x & 0xff:02X} {x >> 8:02X}", f"C 3C {y:02X}", "C 8505 00", "C 39 20"])
        # and the button up again a little later
        extra.setdefault(int(float(sec) * 50) + 10, []).extend(["C 8505 80", "C 39 20"])
    fn_ini, fetch = [], None
    if args.printer:
        fn_ini = ["", "[Printer1]", "type=12", "port=1"]     # Epson 80 (FujiNet's lib/device/sio/printer.h)

        def fetch(web):
            # FujiNet answers 400 while its printer is busy (a few seconds after the last record)
            for _ in range(15):
                try:
                    with urllib.request.urlopen(f"{web}/print", timeout=30) as r:
                        open(os.path.join(work, "paper.pdf"), "wb").write(r.read())
                    return
                except urllib.error.HTTPError:
                    time.sleep(2)
    shots = emushot.run(disk, args.at, os.path.join(work, "screen"), fujinet=True, hsio=args.hsio,
                        instance=args.instance, extra_cmds=extra, dump_mem=args.mem, timeout=int(max(args.at)) * 3 + 120,
                        fn_ini=fn_ini, before_stop=fetch, disk2=args.disk2)
    for s in shots:
        print(s)
    if not args.keep:
        print("(screens are removed: use --keep DIR)")
        shutil.rmtree(work)


if __name__ == "__main__":
    main()
