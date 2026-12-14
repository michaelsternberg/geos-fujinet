# CVT Install: test checklist

CVT Install turns a convert file (`.cvt`) that is on a GEOS disk as a plain file into the GEOS file it holds:
a program, desk accessory, font or document. A plain-file `.cvt` is what an XMODEM download or DOS File Copy
brings in. A `.cvt` in `~/mygeos` does not count: geos-tnfsd already shows it as the GEOS file.

CVT Install is in `~/mygeos` as `cvtinst.cvt`, so it is on drive B. Copy it to drive A on DESK TOP, or run it
from B. Keep a copy of the drive A image before you start.

## 0. Prepare test files on the PC
In a terminal:

```
X=~/Nextcloud/Projects/programming/claude/geos-fujinet
cd ~/Nextcloud/Projects/computers/c64/disks/geos
cd geos-64-unkeyed-collection/++\ GEOS\ Applications*
$X/tools/d64cvt.py extract *.D64 /tmp/x Cory
cp /tmp/x/Cory.cvt ~/mygeos/CORY.CV
head -c 2000 /tmp/x/Cory.cvt > ~/mygeos/BROKEN.CV
```

The `.CV` ending keeps geos-tnfsd from unpacking them: they show on drive B as plain files. `BROKEN.CV` is
cut short on purpose.

## 1. Install a font (drive A)
- [ ] On DESK TOP, open drive B: `CORY.CV` and `BROKEN.CV` have the plain-file (download) icon
- [ ] Copy `CORY.CV` and `BROKEN.CV` to drive A
- [ ] Run CVT Install; use drive -> drive A
- [ ] The list shows "Cory" under Installs as, `CORY.CV` under Convert file, and its size
- [ ] Click it once: the bottom line says "Cory: a font, 6K" (or close)
- [ ] Double click it: "Install this GEOS file:" -> YES; "Installing... nK of nK" counts up
- [ ] "Installed. Delete the convert file?" -> YES: `CORY.CV` leaves the list
- [ ] Quit to DESK TOP: Cory is on drive A with a font icon
- [ ] geoWrite: Cory is in the font menu and text in it looks right

## 2. Install a program
- [ ] Repeat section 0 with FONTVIEWER from the GeoPrint disk (`d64cvt.py list` finds it), as `FONTVIEW.CV`
- [ ] Install it on drive A; it runs from DESK TOP and shows Cory

## 3. Replace and keep
- [ ] Copy `CORY.CV` to drive A again, install it again: "There's a file of that name. Replace it?"
- [ ] NO: nothing changes
- [ ] YES: it installs; the font still works
- [ ] Answer NO to "Delete the convert file?": the `.CV` stays in the list and on DESK TOP

## 4. Errors
- [ ] `BROKEN.CV`: "The convert file is damaged or cut short. Nothing was installed." Drive A's free space
      on DESK TOP is the same as before
- [ ] Rename a convert file on DESK TOP to its GEOS name (e.g. `Cory`): "The convert file has the GEOS
      file's name. Rename it on DESK TOP first."
- [ ] install / delete in the file menu with nothing picked: "Pick a file in the list first."
- [ ] file -> delete on a picked `.CV`: "Delete this convert file?" YES removes it, NO keeps it
- [ ] A disk with no convert files: "No convert (.cvt) files on this disk"
- [ ] A disk too full for the file: "There's no room for it on the disk."

## 5. Drive B (geos-tnfsd)
- [ ] use drive -> drive B; install `CORY.CV` there
- [ ] On the PC, the new file is in `~/mygeos` as a `.cvt`
- [ ] Restart geos-tnfsd with `--read-only`; install on B: an error ending "Is drive B read-only? Nothing
      was installed."; DESK TOP shows B unchanged
- [ ] quit while on drive B: DESK TOP comes back (from drive A) with no error

## 6. The real route: XMODEM
- [ ] On the PC: `python3 platforms/atari/tests/xmsend.py /tmp/x/Cory.cvt --host 0.0.0.0`
- [ ] In the FujiNet Terminal, a TCP phone book entry to the PC's address, port 6517; connect
- [ ] Receive the file as `CORY.CVT`; quit the terminal
- [ ] CVT Install lists it and installs it; the font works (XMODEM's padding removed and put back right)

## 7. Optional: off a DOS disk
- [ ] Put a `.CVT` on an Atari DOS disk; DOS File Copy's <- Copy brings it to the GEOS disk
- [ ] CVT Install lists it and installs it

## Note for each problem
The step, the drive (A or B), the convert file, what the screen showed (a photo), and the geos-tnfsd log if
drive B was involved.
