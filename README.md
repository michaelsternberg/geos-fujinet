# GEOS + FujiNet

Programs for GEOS that use [FujiNet](https://fujinet.online)'s network, the server they talk to, and per
platform a disk that boots GEOS with them. The Atari is the first platform; the layout is ready for the C64 and
the Apple II.

| Program | What it does |
|---|---|
| FConfig | FujiNet's network settings, as FujiNet's FCONFIG shows them (SSID, hostname, addresses, MAC, BSSID, firmware); copies them to the Text Scrap for geoWrite |
| WiFi Setup | scans for networks (strongest first), asks for the password, connects; FujiNet keeps the network |
| News | headlines and their short summaries from news sources in the US, Canada, the UK and Europe, in English, German, French, Spanish or Italian |
| Weather | now and the next three days for a place (a name or a postal code), in the region's units, dates and times |
| GEOS Store | installs, updates and deletes GEOS programs from the server |

They look like any GEOS program: the system font, GEOS's patterns, menus and dialog boxes. News, Weather and the
Store talk to a small server (`server/`), which reads the feeds and [Open-Meteo](https://open-meteo.com) and
answers in short ASCII lines. Classic FujiNet firmware.

## Layout

    apps/
      common/              the same on every platform: FujiNet's commands (fujinet.c), screen pieces (ui.c),
                           the shared settings "FujiNet Prefs" (prefs.c), GEOS disk calls (disk.s)
      transport/<platform> how the platform reaches FujiNet: fn_present(), fn_cmd(), and platform.h (device IDs,
                           free memory for downloads)
      fconfig/ wifi/ news/ weather/ store/    the programs
      icons/               their file icons and Weather's pictures as text (tools/mkicon.py)
    platforms/<platform>/  the disk with GEOS and the programs, and tests in an emulator
    server/                the server (Python's standard library), its tests and deployment
    tools/                 mkicon.py

## The Atari

GEOS from [geos-atari](../geos-atari) (`GEOS_ATARI=dir`, default next to this) on its big SIO disk: one ~16MB
image for D1: of a FujiNet that boots GEOS and is a 15.8MB GEOS disk (geos-atari's README-BigSIO.md). The apps
reach FujiNet through that disk driver's SIO entry ($904E), at the disk's high speed, and keep downloads in
$6000-$7FFF (GEOS on the Atari keeps the screen's back buffer in expanded RAM). A 130XE (128K) or more.

    make                                            # platforms/atari/build/GEOS_FUJINET.ATR
    make FN_SERVER=N:HTTPS://my.server              # the server the apps ask (default N:HTTP://localhost:8089)

needs cc65, Python 3.11+, `dir2atr`, and geos-atari.

## Other platforms

A platform needs:

- `apps/transport/<platform>/`: `fn_present()` and `fn_cmd(device, command, direction, buffer, length, aux1,
  aux2, timeout)` (FujiNet's command set is the same; how it gets there differs: SIO on the Atari, IEC on the
  C64, SmartPort on the Apple II), and `platform.h`: `FN_PLATFORM`, `FN_DEV_FUJI`, `FN_DEV_NET`, `FREE_RAM` and
  `FREE_RAM_SIZE` (on the C64, $6000-$7FFF is GEOS's back buffer: the apps need room elsewhere).
  Best done like the Atari: the GEOS disk driver offers its bus code to programs, so they don't carry their own.
- a cc65 target in `apps/Makefile` (geos-cbm for the C64, geos-apple for Apple GEOS) and its transport files.
- `platforms/<platform>/`: the disk, and `server/packages/<platform>/` for the Store.

## The server

`server/README.md`: what it answers, the regions (us, ca, uk, eu) and languages, news sources (`feeds.toml`),
the Store's programs per platform, privacy, and deploying to fly.io (one machine in North America and one in
Europe behind one hostname).

    python3 server/serve.py --port 8089     # for FujiNet-PC on the same PC
    make test                               # its tests

## Testing on the Atari

To use it: `platforms/atari/run-emu.sh` (atari800 in a window, FujiNet-PC with the disk in D1: read/write, at HSIO
index 8; the mouse is the joystick). atari800's own drive can't boot it (it reads only the first 32768 sectors),
and in atari800 HSIO index 3 stalls MyPicoDOS on this disk.

Headless, for tests (geos-atari's tools/emushot.py runs atari800 and FujiNet-PC and saves GEOS's screen):

    make -C platforms/atari test-app APP=weather AT="66 92" PRESS="62:P 62.5:a 63:r 63.5:i 64:s 65:13 80:17 81:13"
    # or platforms/atari/tests/run_app.py ...  --press SECONDS:KEY  --click SECONDS:X,Y  --keep DIR

The app runs as DESK TOP of a fresh disk; keys go into GEOS's keyboard queue (13 RETURN, 16 up, 17 down, or a
character), clicks to a point (96,112 is YES/OK in GEOS's standard dialog box). The disk is written back, so
`geos-atari/tools/geosimg.py check` can look at it afterwards.

On real hardware: put GEOS_FUJINET.ATR on the FujiNet, mount it in D1: read/write, boot; then FConfig (matches
FujiNet's own FCONFIG; paste into geoWrite), WiFi Setup, News and Weather (with the server deployed and the disk
built for it), the Store (install a program, run it, delete it).

## Known limits

- WiFi passwords are typed in GEOS's text field, as wide as the dialog box (about 30 characters show).
- The Store tells installed programs by name, and updates by their GEOS class (name and version); it asks before
  installing past DESK TOP's 144 files.
- Pasting FConfig's Text Scrap into geoWrite isn't tested yet.

## License

GPL-3.0 (LICENSE).
