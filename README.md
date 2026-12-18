# GEOS + FujiNet

This project provides a set of [FujiNet](https://fujinet.online)-enabled programs for GEOS, the server some of them need, PC tools for working with GEOS data, and for each
platform a disk that boots GEOS with them. The Atari is the first platform. The layout should provide a basis for Apple IIs and C64s with GEOS.

## Getting started

You need:

- **An Atari 130XE**, or an XL or XE expanded to **128K or more** that uses PORTB for bank switching, like the
  130XE. GEOS needs the XL/XE's RAM under the OS ROM, so a 400 or 800,
  even with an Axlon-style upgrade, won't do.
- **A FujiNet** for the Atari, on your WiFi network.
- **A joystick** in port 1: it moves GEOS's pointer, and the button clicks.
- NTSC or PAL; a TV or monitor.

Then:

1. Download `GEOS_FUJINET_130XE.ATR` from the [latest release](https://github.com/michaelsternberg/geos-fujinet/releases/latest).
2. Put it where your FujiNet can reach it: its SD card, or a TNFS host.
3. (Recommended, for faster loading) On your FujiNet's web server, set the HSIO Index to "8. 58Kb".
4. Mount it in **D1:, read/write** (GEOS saves to it), and boot. MyPicoDOS shows its screen for a moment, then GEOS
   starts with DESK TOP.
5. Try Headlines, Weather, or FujiNet Books. These programs query a public server, so there is nothing to set up.

At startup, GEOS sets its clock from FujiNet's, so set your time zone on FujiNet's web page.

## The programs

| Program | What it does |
|---|---|
| FConfig | FujiNet's network settings, as FujiNet's FCONFIG shows them (SSID, hostname, addresses, MAC, BSSID, firmware); copies them to the Text Scrap for geoWrite |
| FujiNet Config | FujiNet's 8 hosts and 8 drive slots, as FujiNet's CONFIG shows them: edits and clears hosts, ejects drives, mounts them read only or read/write. A double click on a host opens its directories and disk images (a filter such as `*.atr`, at most 200 entries a directory); a double click on an image asks for the drive (D2:-D8:, with what each holds) and whether it's writable, mounts it and goes back to the slots. D1: (GEOS's own disk) and its host are locked. Needs geos-atari's SIO call version 4 (frames over 256 bytes) |
| FujiNet Clock | FujiNet's clock as GEOS's start-up reads it (device $45, command $93, APETIME): the status, the bytes received, each value against the kernal's limits, whether GEOS would take it, and GEOS's clock. "repeat every 2 s" counts the outcomes and keeps the last reads; "set GEOS's clock" does what the start-up would; $9A (the time zone set with $99) under "command"; the report to the Text Scrap. A diagnostic, for a GEOS whose date stays at its default: in the GEOS Store, not on the disk |
| WiFi Setup | scans for networks (strongest first), asks for the password, connects; FujiNet keeps the network |
| FujiNet Term | a terminal for telnet BBSes, SSH hosts, raw TCP services and FujiNet's built-in CP/M: 80×24 text, ADM-3A and VT100, a phone book, XMODEM downloads (docs/dev/terminal.md) |
| Headlines | headlines and their short summaries from news sources in the US, Canada, the UK and Europe, in English, German, French, Spanish, Italian, Polish or Czech, and tech news (Ars Technica, Hackaday, heise). A story opens on its page: the headline, when, the summary and below them the story's picture, dithered by the server to fit the Atari's screen and memory (up to 288 pixels wide, its proportions kept for an NTSC or PAL screen); the page scrolls (cursor keys, the scroll bar). options > pictures off: a "Show picture" button instead |
| Scores | (built, but not on the disk or in the GEOS Store: the ESPN API appears to refuse connections from cloud-based servers; a server at home can turn it on with `--scores`, server/README.md "Scores") the scores of one league at a time (no spoilers from the others): the region's leagues in season are in the "league" menu with their number of games (NFL, NBA, NHL, MLB, MLS; Premier League, Championship, Scottish Premiership, Bundesliga, La Liga, Serie A, Ligue 1, Eredivisie, the Champions and Europa Leagues), ← and → go to the one before or after; a double click on a game (or RETURN) shows its page: the score and status, the line score by period, the scoring plays (goals and red cards in football), the leaders and the venue; before a game, when it starts and the season leaders (server/README.md, "A game's page"). From ESPN, through the server |
| FujiNet Reader | feeds (blogs, podcasts; RSS and Atom) and their posts, the way a newsreader shows them: a list of feeds with their new posts counted, a feed's posts (new ones bold), a post read in pages with its headings, paragraphs, code and pictures (drawn by the server, loaded as you reach them). SPACE and the arrows read straight through a post, T and B go to its top and bottom; a post or a page prints (as text, or as graphics with its pictures and accents). Feeds are added by a site's or a feed's address, renamed, removed and moved (OPTION+up, down); it keeps your place in each feed. "help", "keys" lists the keys |
| FujiNet Books | a library of public-domain science fiction and fantasy from Project Gutenberg, read a page at a time: the server lays out the pages for GEOS's screen. A shelf of your books with your progress in each, the library by author, a book's details and cover, its chapters, bookmarks |
| Weather | now and 15 days from today, three days per page, for a place (a name or a postal code), in the region's units, dates and times; it keeps the place and opens with it |
| GEOS Store | installs, updates and deletes GEOS programs on your desktop's drive A or (when GEOS has one) drive B.|
| ATR Export | writes a disk image (`.ATR`, as the FujiNet Terminal downloads one from a BBS) to an Atari disk in D2:, D3: or D4: (FujiNet's or a real drive), a form: the source image, the target drive (what's in it shown as it's chosen), "Format Dn:" (to the image's single, enhanced, double or double-sided double density) and, while that's ticked, "Skip empty sectors" under it (the image's all-$00 sectors aren't written when the format is seen to clear the disk, on a real drive or an SIO2SD-like one; FujiNet's format changes nothing, so on its drives a note says every sector is written), Export with a progress bar. Never writes D1:, a GEOS disk, or D2: while GEOS uses it as drive B; puts back the $1A bytes XMODEM's padding took off an image's end |
| ATR Import | the other way: an Atari floppy in D2:, D3: or D4: (single, enhanced, double or double-sided double density) read into a disk image on drive A or B, `DISK001.ATR` on (the name typed if wanted), for the terminal to send, or FujiNet or a PC to use (on a geos-tnfsd drive it's the directory's plain `.ATR`). A sector that can't be read stops it, or (unticked) is filled with zeros and listed, in the message and the file's info |
| DOS File Copy | copies files between a GEOS disk and an Atari DOS disk in D2:, D3: or D4:, both ways: a downloaded `.XEX` onto a DOS floppy to load from DOS, a program off one for the terminal to send. Two panels (GEOS's files, the DOS disk's, sorted by name; a GEOS file's size in the DOS disk's sectors), Copy -> and <- Copy; the file menu renames or deletes a file on the DOS disk. DOS 2.0S, 2.0D, 2.5 and MyDOS double-sided double density (1440 sectors); the data written first, the directory and the allocation table last, so a copy stopped or failed leaves the DOS disk as it was. Checked against atr's own check and dir2atr's MyDOS disks |
| CVT Install | makes a convert file (`.cvt`, the C64 GEOS world's way of putting a GEOS file on the internet) that's on a GEOS disk as a plain file, an XMODEM download or a file DOS File Copy took off a DOS disk, into the GEOS program, desk accessory, font or document it holds, on the same disk (drive A or B); then offers to delete the `.cvt`. Written as the GEOS Store writes a download (common/cvt.c), so a failure leaves the disk as it was; the `$1A`s XMODEM's padding took off a file's end are put back |
| FujiNet Epson | a printer driver: geoWrite, geoPaint and the rest print on FujiNet's printer (set to "Epson 80" on its web page, which makes a PDF) or an Epson FX-80 |

They look like any GEOS program: the system font, GEOS's patterns, menus and dialog boxes. Headlines, Weather, Scores,
the Reader, Books and the Store talk to a small server ("The server", below), which reads the feeds,
[Open-Meteo](https://open-meteo.com), Project Gutenberg's books and ESPN and answers in short ASCII lines. Classic
FujiNet firmware.

Headlines, Weather and Scores show the letters with accents of their language (ą ł ż, č ř ů, ä ß, é ç, ñ ¿ ...): "FujiNet
Fonts" on the disk is GEOS's system font with a language's letters added, a font for each (`tools/mkfont.py`,
made from geos-atari's system font at build time). A GEOS font holds at most 127 characters, so 31 more than
ASCII: the server sends a language's letters as those codes (`server/geosnet/charset.py`, `charset=geos1`) and
spells the rest in ASCII. Without the file the apps use the system font and plain ASCII.

On the disk: DESK TOP and, on its first page, FConfig, FujiNet Config, WiFi Setup, the Terminal, Headlines,
Weather and the GEOS Store; FujiNet Reader, FujiNet Books, DOS File Copy, ATR Import, ATR Export, CVT Install,
FujiNet Epson, FujiNet Fonts, geoWrite, GeoDex, Calendar (its years 20xx), Note Pad, Text Manager, the fonts
(California, Roma, Dwinelle, University), "PC Tools" (the PC tools below, in brief) and the online game SYN-ACK
WIRE with its instructions. Games, calculators, the other desk accessories, updates of the disk's programs and
FujiNet Clock are in the GEOS Store.

## The server: the public one, or your own

The network programs don't talk to news sites, Open-Meteo, or Project Gutenberg themselves: a small Python server
(`server/`) fetches and trims what they need and answers in short lines a 6502 can handle, with pictures dithered
to fit the screen. It also holds the GEOS Store's programs.

The release's disk uses the public server, `N:HTTPS://geos-fujinet.fly.dev`. To run your own, at home or on any
host, you need Python 3.11 or later, plus Pillow for pictures (`pip install pillow`).

    python3 server/serve.py --port 8089

Then choose options > "server..." in Headlines, Weather or the GEOS Store and type its address, such as
`N:HTTP://192.168.1.20:8089`: all the programs use it (it's kept in FujiNet Prefs). Or build the disk for it
(below). A new server's Store is empty until `make packages FN_SERVER=...` has copied the programs in, and its Books library until
`tools/books_fetch.py` has fetched the works from Project Gutenberg.

### Building the disk for your server

Step by step, on Linux (macOS is similar, with Homebrew). Here the server runs on a computer whose address on your
network is 192.168.1.20 (`hostname -I` shows it on Linux), on port 8089:

    # once: the tools (Debian or Ubuntu)
    sudo apt install git make cc65 python3 python3-pil
    # and dir2atr, from Hias's AtariSIO tools (https://www.horus.com/~hias/atari/), on your PATH

    # once: the two repositories, side by side (geos-atari's big-sio branch: the disk's GEOS and its tools)
    git clone -b big-sio https://github.com/michaelsternberg/geos-atari
    git clone https://github.com/michaelsternberg/geos-fujinet
    cd geos-fujinet

    # the disk, for your server
    make FN_SERVER=N:HTTP://192.168.1.20:8089
    # it's platforms/atari/build/GEOS_FUJINET_130XE.ATR: put it on your FujiNet as in Getting started

    # the GEOS Store's programs (built for your server too) and the Books library
    make packages FN_SERVER=N:HTTP://192.168.1.20:8089
    python3 tools/books_fetch.py

    # run the server (leave it running)
    python3 server/serve.py --port 8089

`make` builds geos-atari's GEOS first, then the programs and the disk. The address is the one the FujiNet uses to
reach your computer: not `localhost`, unless it's FujiNet-PC on the same computer. Keep it no longer than the public
server's (30 characters), and leave off a `/` at the end: the Reader has only a few bytes to spare for it.

`server/README.md` has the rest: what it answers, the regions (us, ca, uk, eu) and languages, the news sources
(`feeds.toml`), the Store's programs, privacy, and deploying it to a host.

## PC tools

Python scripts for moving GEOS files between your computer and the Atari (`docs/user/tools.md` has them all, and the disk
has the same as the geoWrite document "PC Tools"):

- `tools/geos-tnfsd.py`: share a directory on your computer as drive B (below).
- `tools/md2geowrite.py`: a Markdown file as a geoWrite document.
- `tools/d64cvt.py`: the GEOS files on C64 disk images (`.d64`) as `.cvt` files.

They need nothing else: geos-tnfsd uses `tools/geosimg.py` next to it, a copy of geos-atari's (`make test` checks
that the two are the same).

### geos-tnfsd: share a directory on your computer as drive B

`tools/geos-tnfsd.py` is a small TNFS server (the protocol FujiNet's TNFS hosts speak) for your own computer. It
serves one disk image built from a directory's GEOS files (`.cvt`, as cc65's GEOS target and C64 GEOS archives have
them): mounted in FujiNet's D2:, GEOS shows the directory as drive B. It works both ways:

- **The directory to GEOS**: when the directory's `.cvt` files change, it builds the image again (once they have stopped
  changing for a second, so a `make` in progress isn't caught halfway, and not while GEOS is writing) with a new
  serial number, and GEOS reads it afresh the next time drive B is opened.
- **GEOS to the directory**: what GEOS saves, copies or changes on drive B is written to the directory as `.cvt` files
  once GEOS has stopped writing for a second and the disk is consistent (named after the GEOS file: "Letter" is
  `Letter.cvt`); a file deleted on drive B moves to `.geos-trash/` in the directory, nothing is erased. These don't
  count as the directory changing. `--read-only` turns this off (GEOS's writes fail). Python 3 only, no packages; it uses
`tools/geosimg.py`, next to it. It isn't the apps' server
(above): that one answers the programs, geos-tnfsd serves a directory as a disk.

    python3 tools/geos-tnfsd.py ~/myapp/build              # serves BUILD.ATR on UDP port 16384
    python3 tools/geos-tnfsd.py ~/geos-files --name FILES  # FILES.ATR
    python3 tools/geos-tnfsd.py ~/geos-files --read-only   # GEOS can't change the directory
    python3 tools/geos-tnfsd.py ... --verbose              # every TNFS request in its output

What for:

- **Developing a GEOS program**: point it at the build directory. Each cycle is `make`, then on the Atari open drive B
  again (close its window, click its icon) and double click the new build: nothing to copy, install or remount.
  What the program saves on drive B lands in the directory.
- **Moving GEOS files between a PC and the Atari**: put `.cvt` files (from a C64 GEOS archive, say) into the directory
  and copy them from drive B to drive A on DESK TOP; copy files from drive A to drive B (a geoWrite document) and
  they appear in the directory as `.cvt`.
- **Plain files, both ways**: a GEOS file carries more than its data (an icon, a type, a description, and for a
  program or document several parts), which a PC's directory can't hold, so on the PC it's packed in a Convert file,
  `.cvt`, the C64 GEOS world's way of putting one on the internet. A file that's only data doesn't need that:
  - **A download is the file itself**: what the FujiNet Terminal saves on drive B (an `.XEX`, an `.ATR`, a text
    file from a BBS) is written to the directory as it is, under its own name, `GAME.XEX`, not `GAME.XEX.cvt`. So is
    the terminal's XMODEM LOG, a disk image ATR Import makes, and any non-GEOS file.
  - **The directory's plain files are on drive B**: anything in the directory that isn't a `.cvt` (and isn't hidden)
    shows on drive B as a data file, its name cut to 16 characters: the terminal can send it to a BBS.
  - **FujiNet sees them too**: besides `BUILD.ATR`, FujiNet's CONFIG lists the directory's plain files: mount a
    downloaded `.ATR` in a drive, or boot an `.XEX`, straight from the directory.
  A file downloaded before this (2026-11-12) stays a `.cvt`; GEOS programs and documents always are.

Setting it up once, on FujiNet's web page (or FujiNet's CONFIG on the Atari): add a host slot of type TNFS with
your computer's address (`localhost` for FujiNet-PC on the same computer), and mount `BUILD.ATR` from it in D2:,
read/write (read-only if you only want the directory on the Atari). Drive B is the directory: GEOS looks at D2: at
start-up and whenever DESK TOP starts again, so mounted after boot, it's there once a program quits (open and
quit any program, FConfig say; not a desk accessory such as Calendar or Note Pad, which goes back without DESK
TOP starting again). FujiNet has to mount it then and there: some FujiNet-PC builds' web pages only save the
choice for FujiNet's next start (the Atari's next reboot). In the emulator:

    TNFS=localhost platforms/atari/run-emu.sh       # D2: from geos-tnfsd on this computer (TNFS_DISK=FILES.ATR...)

Limits:

- **After the directory changes, open drive B again before saving to it** (close its window, open drive A, then drive
  B): the rebuilt disk has its files in other places, and an open window still shows the old ones (wrong icons).
  If GEOS writes to drive B from that old view anyway, geos-tnfsd notices (each build has a new volume ID, and GEOS
  must have read the new disk header before writing) and saves nothing to the directory: what GEOS wrote is kept in
  `.geos-trash/drive-B-<time>.atr` (`tools/geosimg.py extract` gets a file off it), drive B is built again from the
  directory, and its output says so.
- **Restarting geos-tnfsd** (Ctrl+C, then start it again) doesn't need a reboot on the Atari: FujiNet's connection
  is saved when it stops (`.geos-tnfsd-sessions.json` in the directory) and taken up again when it starts. Open drive B
  again on DESK TOP afterwards: the disk is built afresh. (Killed hard, with `kill -9`, nothing is saved: reboot the
  Atari, and the output says so.)
- **If GEOS leaves drive B half-written** for over a minute (a program waiting in a dialog, or one that stopped
  part-way), the output says what's wrong and keeps the image as it is in
  `.geos-trash/drive-B-<time>-unfinished.atr`; nothing goes to the directory until GEOS finishes. Directory changes made
  meanwhile wait too, and the output says so. Restarting geos-tnfsd builds drive B from the directory again.
- Don't change the same file on both sides at once: the directory's changes are read in only when GEOS isn't writing,
  and GEOS's are written out only when the disk is consistent; if both changed, the last one written wins.
- At most 144 files (DESK TOP's limit) and 8000K, `.cvt` and plain ones together; files that don't fit, or `.cvt`s
  that aren't GEOS files, are left out and named in geos-tnfsd's output. Two plain files whose names agree in their
  first 16 characters: the second is left out.
- The image has the size of the FUJINET disk (126 tracks; `--tracks` for a GEOS built with another `BIG_TRACKS`).
- FujiNet keeps the last 512 bytes it read of an image: if drive B still shows the old files right after a build,
  open drive A and then drive B again.
- Drive B's disk needs a name other than drive A's (`--name`): DESK TOP takes two disks of the same name for one
  and quietly doesn't copy between them (geos-atari's own disk is called GEOS, as a directory named geos would be).
- TNFS has no passwords or encryption: run it on your own network.

## Building

GEOS from [geos-atari](https://github.com/michaelsternberg/geos-atari) (`GEOS_ATARI=dir`, default next to this) on
its big SIO disk: one ~8MB image for D1: of a FujiNet that boots GEOS and is an 8000K GEOS disk (geos-atari's README-BigSIO.md; DESK TOP's
144 files fill far less). GEOS's clock comes from FujiNet's at start-up (set FujiNet's time zone on its web page;
run-emu.sh gives FujiNet-PC this PC's). The apps reach FujiNet through that disk driver's SIO entry ($904E), at
the disk's high speed, and keep downloads in $6000-$7FFF (GEOS on the Atari keeps the screen's back buffer in
expanded RAM). A 130XE (128K) or more.

    make                                            # platforms/atari/build/GEOS_FUJINET_130XE.ATR
    make FN_SERVER=N:HTTPS://my.server              # the server the apps ask (default N:HTTP://localhost:8089)
    make -C platforms/atari data                    # build/DATA.ATR: an empty disk for D2:, GEOS's drive B

needs cc65, Python 3.11+, `dir2atr`, and geos-atari. SYN-ACK WIRE goes on the disk when a
[syn-ack-wire](https://github.com/michaelsternberg/syn-ack-wire) checkout next to this one has built it
(`SYN_ACK_WIRE=dir`, its `client` directory); `make -C platforms/atari packages` copies the GEOS Store's programs to
the server (`server/packages/atari`). Making a release: `docs/dev/release.md`.

### Layout

    apps/
      common/              the same on every platform, a library (a program links the modules it calls):
                           FujiNet's commands (fujinet.c), N1: (net.c), HTTP (http.c), screen pieces (ui.c,
                           uiwrap.c, uilist.c, password.c), the shared settings "FujiNet Prefs" (prefs.c), a data
                           file written (datafile.c), a convert file written to the disk as it comes (cvt.c), GEOS
                           disk calls (disk.s)
      transport/<platform> how the platform reaches FujiNet: fn_present(), fn_cmd(), and platform.h (device IDs,
                           free memory for downloads)
      fconfig/ config/ wifi/ term/ headlines/ scores/ reader/ books/ weather/ store/ clock/
                           the programs (atrexport/, atrimport/, filecopy/: the Atari Disk Tools;
                           cvtinst/: CVT Install)
      printer/             FujiNet Epson (epson.s); where its bytes go is transport/<platform>/prn.inc
      icons/               their file icons and Weather's pictures as text (tools/mkicon.py)
    platforms/<platform>/  the disk with GEOS and the programs, and tests in an emulator
    server/                the server (Python's standard library, Pillow for pictures), its tests and deployment
    tools/                 for you (each script's --help): geos-tnfsd.py (a directory as drive B), md2geowrite.py
                           (a Markdown file as a geoWrite document, with its pictures), d64cvt.py (a C64 disk
                           image's GEOS files as .cvt files), geosimg.py (geos-tnfsd's: a copy of geos-atari's)
                           for the build: mkfont.py (FujiNet Fonts), mkicon.py, mkbookfont.py and mkfixfont.py
                           (Books' and the Reader's fonts), mkvtfont.py and mkvtlang.py (the Terminal's),
                           calendar2000.py, books_fetch.py (Books' library from Project Gutenberg),
                           books_catalog.py (a web page of the library, for choosing works), mkfontwidths.py
                           (md2geowrite's font widths, from the disk's fonts)
    docs/user/             tools.md (the PC tools; on the disk as "PC Tools")
    docs/dev/              terminal.md (the Terminal's design), hardware-checklist.md and cvt-install-tests.md
                           (testing on the Atari), release.md (making a release)

## Testing on the Atari

    make test                               # the server's and the PC tools' tests

To use it: `platforms/atari/run-emu.sh [DISK.ATR [DISK2.ATR]]` (atari800 in a window, FujiNet-PC with the disk in
D1: read/write, and DISK2 in D2: as drive B, at HSIO index 8; the mouse is the joystick). In atari800 HSIO index 3
stalls MyPicoDOS on this disk.

Headless, for tests (geos-atari's tools/emushot.py runs atari800 and FujiNet-PC and saves GEOS's screen):

    make -C platforms/atari test-app APP=weather AT="66 92" PRESS="62:P 62.5:a 63:r 63.5:i 64:s 65:13 80:17 81:13"
    make -C platforms/atari test-printer    # a test page through FujiNet Epson: FujiNet-PC's PDF as PNGs
    # or platforms/atari/tests/run_app.py ...  --press SECONDS:KEY  --click SECONDS:X,Y  --keep DIR

The app runs as DESK TOP of a fresh disk; keys go into GEOS's keyboard queue (13 RETURN, 16 up, 17 down, or a
character), clicks to a point (96,112 is YES/OK in GEOS's standard dialog box). The disk is written back, so
`tools/geosimg.py check` can look at it afterwards.

On real hardware: put GEOS_FUJINET_130XE.ATR on the FujiNet, mount it in D1: read/write, boot; then FConfig (matches
FujiNet's own FCONFIG; paste into geoWrite), WiFi Setup, Headlines and Weather (with a server running, and the disk
built for it or "server..." set to it), the Store (install a program, run it, delete it).

## Other platforms

A platform needs:

- `apps/transport/<platform>/`: `fn_present()` and `fn_cmd(device, command, direction, buffer, length, aux1,
  aux2, timeout)` (FujiNet's command set is the same; how it gets there differs: SIO on the Atari, IEC on the
  C64, SmartPort on the Apple II), and `platform.h`: `FN_PLATFORM`, `FN_DEV_FUJI`, `FN_DEV_NET`, `FREE_RAM` and
  `FREE_RAM_SIZE` (on the C64, $6000-$7FFF is GEOS's back buffer: the apps need room elsewhere).
  Best done like the Atari: the GEOS disk driver offers its bus code to programs, so they don't carry their own.
- a cc65 target in `apps/Makefile` (geos-cbm for the C64, geos-apple for Apple GEOS) and its transport files.
- `platforms/<platform>/`: the disk, and `server/packages/<platform>/` for the Store.

## Known limits

- FujiNet Term keeps its screen's display list at $7000, inside the bank-switched window, and relies on the 130XE's
  separate ANTIC access (ANTIC reads main memory while GEOS has a bank in). Some XL memory upgrades, Rambo-style
  ones for example, switch ANTIC along with the CPU: there the Terminal's screen may break up. The other programs
  keep their screen above $A000, outside the window. Not tested on such an upgrade.
- WiFi passwords are typed in GEOS's text field, as wide as the dialog box (about 30 characters show).
- The Store tells installed programs by name, and updates by their GEOS class (name and version); it asks before
  installing past DESK TOP's 144 files.
- Pasting FConfig's Text Scrap into geoWrite isn't tested yet.
- FujiNet Fonts: capitals with an accent are a line shorter (the system font has no room above them), with the
  accent one line high. A language's set has 31 letters and signs: French has no æ, ÿ, Æ, Ÿ, Ü, Czech no €; a
  name from another language (a Czech place in the Polish edition) is spelled in ASCII where its set lacks one.
- FujiNet Epson: GEOS's 80 dpi across are printed at 120 dpi (2 dots as 3), down at 72 dpi (8 pins), so a page
  is about 10% wider than tall compared to the screen, as with GEOS's own Epson drivers. On the Atari a column of
  graphics that is $9B (ATASCII's EOL, which ends FujiNet's printer record) loses its bottom dot. FujiNet's PDF
  ends with a blank page (the last form feed). Tested: geoWrite (high quality) in the emulator and tests/prntest;
  not yet geoWrite's draft and NLQ, geoPaint, or real hardware.
- C64 programs print what they draw into GEOS's background screen, at its C64 address (geoWrite: $7680). On the
  Atari that screen is in the 130XE's bank 0, a line after the other: the driver reads it through geos-atari's
  SIO block (SioBack, version 2) and clears it after each row (geoWrite clears it at $7680 in main memory).

## License

GPL-3.0 (LICENSE).
