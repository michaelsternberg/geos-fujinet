#!/usr/bin/python3
"""Print a test page through the FujiNet Epson printer driver in atari800 + FujiNet-PC (its printer set to Epson 80).

    tests/run_prntest.py [--keep DIR] [--hsio N]

tests/prntest (as DESK TOP of a big SIO disk with the driver) loads the driver and prints a page of graphics (a
frame, a diagonal, text from the screen, columns of $9B) and a page of text, draft then NLQ. FujiNet-PC's PDF is
fetched before it stops (DIR/paper.pdf, and paper-N.png of its pages) along with GEOS's screen (DIR/screen-000.png,
which shows the driver's errors: 7 numbers, all 00 when it went well).
"""

import argparse
import glob
import os
import subprocess
import sys
import tempfile
import time
import urllib.error
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
APPS = os.path.abspath(os.path.join(HERE, "..", "..", "..", "apps"))
GEOS_ATARI = os.path.abspath(os.environ.get("GEOS_ATARI", os.path.join(HERE, "..", "..", "..", "..", "geos-atari")))
sys.path.insert(0, os.path.join(GEOS_ATARI, "tools"))
import emushot  # noqa: E402

XEX = os.path.join(GEOS_ATARI, "build", "atari_130_bigsio", "GEOS_BIGSIO.XEX")
EPSON_80 = 12           # FujiNet's printer types (lib/device/sio/printer.h)


def main():
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    p.add_argument("--keep", help="keep the disk, the PDF, screens and logs here")
    p.add_argument("--hsio", type=int, default=-1)
    p.add_argument("--instance", type=int, default=9)
    p.add_argument("--seconds", type=int, default=600)
    args = p.parse_args()
    work = args.keep or tempfile.mkdtemp(prefix="prntest.")
    os.makedirs(work, exist_ok=True)
    subprocess.run(["make", "-C", APPS, "build/atari/epson.cvt"], check=True, stdout=subprocess.DEVNULL)
    src = os.path.join(HERE, "prntest")
    cvt = os.path.join(work, "prntest.cvt")
    lbl = os.path.join(work, "prntest.lbl")
    subprocess.run(["cl65", "-t", "geos-cbm", "-O", "-Ln", lbl, "-o", cvt, "prntest.grc", "prntest.c", "prn.s"],
                   cwd=src, check=True)
    for o in glob.glob(os.path.join(src, "*.o")):
        os.remove(o)
    done = next(int(f[1], 16) for f in (ln.split() for ln in open(lbl)) if len(f) == 3 and f[2] == "._done")
    disk = os.path.join(work, "prntest.atr")
    subprocess.run([sys.executable, os.path.join(GEOS_ATARI, "tools", "mkbigatr.py"), "--xex", XEX, "-o", disk, cvt,
                    os.path.join(APPS, "build", "atari", "epson.cvt")], check=True, stdout=subprocess.DEVNULL)
    pdf = os.path.join(work, "paper.pdf")

    def fetch(web):
        # FujiNet answers 400 while its printer is busy (a few seconds after the last record)
        for _ in range(15):
            try:
                with urllib.request.urlopen(f"{web}/print", timeout=30) as r:
                    open(pdf, "wb").write(r.read())
                return
            except urllib.error.HTTPError:
                time.sleep(2)

    emushot.run(disk, [], os.path.join(work, "screen"), fujinet=True, hsio=args.hsio, instance=args.instance,
                timeout=args.seconds, until=done, fn_ini=["", "[Printer1]", f"type={EPSON_80}", "port=1"],
                before_stop=fetch)
    if not os.path.exists(pdf):
        raise SystemExit(f"no PDF from FujiNet-PC (logs in {work})")
    subprocess.run(["pdftoppm", "-png", "-r", "100", pdf, os.path.join(work, "paper")], check=True)
    for f in sorted(glob.glob(os.path.join(work, "paper*.png"))) + [os.path.join(work, "screen-000.png")]:
        print(f)


if __name__ == "__main__":
    main()
