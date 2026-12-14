# FujiNet Terminal: testing the emulation

The terminal's emulation (`apps/term/emu.c`, VT100 and ADM-3A) is plain C apart from what record 0 and `vt.s`
give it. Built for the PC as well, the same bytes can go through both and the screen copies be compared:
- **A difference means the Atari isn't running `emu.c` the way C says it should.** cc65 2.19 has miscompiled
  it once (`emu.c`, the CSI parameters), and an emulator screenshot doesn't show which line is wrong.
- **The PC's screens show whether the emulation is right,** read against what the program expects: vttest
  says on each screen what it should look like.

## The pieces

| | |
|---|---|
| `make` | `build/emu`: `emu.c` with `host.c` in place of record 0 and `vt.s` (no drawing) and `stub/` in place of cc65's headers. `build/emu OUTDIR FILE...` runs the files through in turn and writes the screen copy after each to `OUTDIR/nNN.scr` (`ADM=1`: ADM-3A; `CS=1`: the ANSI character set). `build/emu --keypad` shows what each CX-85 key sends; `build/emu --keys` what keys send with SELECT up and down (the language's letters as UTF-8) and OPTION+C. |
| `record.py OUTDIR KEY... -- COMMAND...` | Runs a program on an 80×24 pty with `TERM=vt100` and saves what it sends, a chunk per key: `record.py /tmp/t1 '1\r' '\r' '\r' -- vttest`. |
| `playback.py CHUNKDIR OUTDIR [--adm \| --ansi] [--book] [--lang pl] [--gap S]` | Sends the chunks over `tcp` to the terminal in atari800 + FujiNet-PC (`../run_app.py`), dumps its memory after each, and compares its screen copy with `build/emu`'s. The terminal connects from a Phone Book of one entry put on the disk. `--adm`, `--ansi`: ADM-3A, or VT100's ANSI character set, chosen in the options dialog first (`--ansi --book`: the entry's own). `--lang`: a Terminal Prefs with that language (its letters aren't the PC build's: look at `render.py`'s picture). Needs `apps/build/atari/term.cvt` (`make -C apps term`). |
| `screens.py FILE.scr...` or `screens.py --mem MEM.bin LBL` | Screen copies as text: inverse in swapped case, line drawing as `#`. |
| `render.py MEM.bin LBL OUT.png` | The screen as ANTIC shows it. emushot's PNGs are screen memory in order, and after the terminal has scrolled its rows aren't in order there (each line has its own address in the terminal's display list). |

`LBL` is `apps/build/atari/term.lbl`.

## A test

```
make -C ../../../../apps term
./record.py /tmp/vt8 '8\r' '\r' '\r' '\r' '\r' '\r' '\r' '\r' -- vttest
./playback.py /tmp/vt8 /tmp/vt8-out
./screens.py /tmp/vt8-out/n0*.scr
```

`playback.py` prints, for each screen, whether the Atari's screen copy and cursor are the same as the PC's, and
the rows that differ.

- **Timing:** a chunk gets `--gap` seconds (default 10), or more for a long one (a second per 800 bytes; the
  Atari draws about 1,400 characters a second).
- **When a screen differs:** first see if the Atari simply hadn't finished. A chunk of many line inserts
  (vttest 8's accordion) or a full screen of short sequences may want a larger `--gap`. Then look at that
  chunk's bytes.
- **What's been checked this way** (`docs/dev/terminal.md`, step 4):
  - vttest tests 1, 2, 3 and 8;
  - vim, less, nano and top;
  - the ADM-3A test pattern and WordStar 3.30's screen.

  The 132-column screens are wrong on both: the terminal has 80 columns.
