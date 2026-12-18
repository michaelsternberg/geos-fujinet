# Real-hardware test checklist for the Atari Disk Tools and geos-tnfsd

## Setups

- 130XE (or XL with 128K XE-style bank-switched memory)
- FujiNet
- GEOS_FUJINET_130XE.ATR mounted in D1: on the FujiNet.

Note the FujiNet firmware version (FConfig shows it).
Before writing to a disk, make a copy of it (an ATR on the PC, or a spare floppy).

## 0. Start-up
- [ ] GEOS boots from D1: at high speed; DESK TOP opens; the clock shows FujiNet's time
- [ ] If the clock stayed at GEOS's default date: install FujiNet Clock from the GEOS Store, open it and note its first read (the status,
      the bytes, which check says BAD), then "repeat every 2 s" for a minute; "copy to Text Scrap" for the report.
      Status 138/139/144: the command or its answer didn't get through (the bus, its speed). Status 1 with a value
      BAD (a year of 70 or over 99, say): FujiNet answered, but its clock wasn't set yet at start-up. All ok now:
      it was the start-up's timing; "set GEOS's clock" sets it
- [ ] FConfig shows the network settings; WiFi Setup shows the current network

## 1. geos-tnfsd (share a directory as drive B)
- [ ] Drive B opens on DESK TOP; the directory's files are there with the right icons (plain files: the download icon)
- [ ] A file copied to the directory on the PC appears after drive B is opened again
- [ ] A file copied from A to B on DESK TOP appears in the directory as the right file (a `.cvt`, or a plain file)
- [ ] A file deleted on B goes to `.geos-trash/` in the directory
- [ ] Restart geos-tnfsd (Ctrl+C, start again) with the Atari on: drive B still opens, no disk error
- [ ] Stop the WiFi for a moment (or move away) during a copy to B: what GEOS shows, and the geos-tnfsd log
- [ ] Leave it on for an hour: no "stuck" reports in the log

## 2. DOS File Copy
For each disk: DOS 2.0S (single density), DOS 2.5 (enhanced density, with a file above sector 719), MyDOS
double-sided double density. On a FujiNet D2: first, then a real drive if there is one.
- [ ] The DOS disk's files are listed, sorted, with their sizes; a locked file can't be renamed or deleted
- [ ] Copy -> a `.XEX` from GEOS to the DOS disk; the bar ends full with "Completed: N sectors"
- [ ] Boot the DOS disk on the Atari: the directory lists the file; it loads and runs
- [ ] The free sectors in DOS's directory listing are the number before the copy minus the file's size
- [ ] <- Copy a file off the DOS disk; on the PC (via drive B or the terminal) it's byte for byte the original
- [ ] Rename and delete from the file menu; DOS then shows the change, and the free sectors are right
- [ ] A copy that doesn't fit is refused; the DOS disk is unchanged
- [ ] A file that already exists: "File already exists. Use file menu to rename or delete."
- [ ] Swap the DOS disk while File Copy is open, then rename: "The DOS disk has changed."
- [ ] Pull the disk / switch the drive off mid-copy: an error dialog, and the DOS disk still reads as before

## 3. ATR Export
- [ ] Export a single-density and a double-density image to D2: (with "Format D2:"); boot it or read it in DOS
- [ ] Export to a real drive in D3: or D4:, if there is one
- [ ] On a real drive, a mostly empty image with "Format" and "Skip empty sectors": the message says how many were
      skipped, and the disk boots / reads the same; time it, and the same image with Skip unticked
- [ ] "Skip empty sectors" shows only while Format is ticked; on a FujiNet drive a note says every sector is
      written in its place
- [ ] On another virtual drive (SIO2SD, SIO2PC, RespeQt), if there is one: with Format and Skip, the message says
      how many were skipped, or "format didn't clear: all written"; either way the disk reads the same as the image
- [ ] D2: while it's GEOS's drive B is refused; D1: is never offered

## 4. ATR Import
- [ ] Import a floppy (each density there is) to drive A, then to drive B: on the PC the `.ATR` mounts in
      an emulator, and atr's check passes
- [ ] A disk with a bad sector: stops, or (unticked) zeros it and lists it in the message and the file's info
- [ ] Export the imported image back to another disk; it boots / reads the same

## 5. The terminal
- [ ] Download a `.XEX` and an `.ATR` over XMODEM from a BBS; copy the `.XEX` to a DOS disk; export the `.ATR`
- [ ] Send a file taken off a DOS disk back over XMODEM
- [ ] Download a GEOS program as a `.cvt` over XMODEM; CVT Install lists it, installs it, it runs from DESK TOP

## Note for each problem
The step, the disk (DOS, density, real drive or FujiNet), what the screen showed (a photo), the geos-tnfsd log
if drive B was involved, and the FujiNet's firmware version.
