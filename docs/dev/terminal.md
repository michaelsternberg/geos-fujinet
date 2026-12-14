# FujiNet Terminal for GEOS: design and progress

This is a terminal program for GEOS on the Atari 130XE. It connects through FujiNet's N: device to:

- RunCPM, FujiNet's built-in CP/M;
- telnet BBSes;
- SSH hosts;
- raw TCP services.

This file is the design and the to-do list. It is kept up to date so the work can be picked up again by anyone, at any point. Ticked items are done and tested in atari800 + FujiNet-PC.

## Goals

- **80×24 text** on GEOS's 320×200 screen, using 4×8 characters (24 rows take 192 lines; the bottom 8 lines are a status line).
- **ADM-3A and VT100 emulation,** switchable at any time and remembered per phone book entry.
- **A phone book** of telnet BBSes, SSH hosts and TCP services, with CP/M as a built-in entry. Usernames are stored; passwords are optional (see [Passwords](#passwords)).
- **SSH to a modern computer** is a main use case, so it must be comfortable: VT100, 80×24, arrow keys, CTRL keys, a fast enough screen.
- Stock GEOS menus and dialogs for everything outside the terminal screen itself.

Not goals: baud rates (there is no serial line; N: is a network stream), 132 columns, or a full ANSI colour BBS experience. IBM graphics characters for ANSI art are listed under "Later".

## Connections (FujiNet N: device)

All four types use N1: (SIO device $71) and the existing N1: calls in `apps/common/net.c`: `n_open`, `n_status`, `n_read`, `n_write` and `n_close`. The devicespec is opened read/write (aux1 = 12) with no end-of-line translation (aux2 = 0).

| Type | Devicespec | Notes |
|------|------------|-------|
| CP/M | `N:CPM://` | RunCPM runs as a task inside FujiNet, with 2K queues in each direction. The host and path are ignored. The CP/M disks are folders on the SD card (`/CPM/A/0/...`). Supported in FujiNet-PC v1.5.1-37 (`lib/network-protocol/CPM.cpp`). |
| Telnet | `N:TELNET://host:port/` | The firmware handles the option negotiation (libtelnet). |
| SSH | `N:SSH://user:pass@host:port/?term=vt100&cols=80&rows=24` | Password login. Without a password, the firmware logs in with the key `/.ssh/id_ed25519` from the SD card instead. `term` is `vt100` or `adm3a`, following the emulation. The firmware doesn't verify the host key yet (a TODO in `SSH.cpp`), and the README says so. |

**FujiNet-PC notes:**
- The SSH key is read from `SD/.ssh/id_ed25519` relative to FujiNet-PC's working folder (`SD_BASE_PATH` in `SSH.cpp`), not from the SD folder given with `-s`. Worth reporting to the FujiNet team.
- libssh also reads the PC user's `~/.ssh/config`.
- `localhost` may resolve to IPv6 (::1); use 127.0.0.1 for a server that only listens on IPv4.
| TCP | `N:TCP://host:port/` | Raw socket, for MUDs and services that don't speak telnet. |

**Telnet or TCP? (for the user manual.)** A BBS "on port 23" isn't always telnet, and only downloads tell the difference, so it's easy to get wrong (2026-11-12):
- **Telnet** for anything that really runs telnet: Synchronet, Mystic and most BBS software on a PC or a Raspberry Pi, and Linux machines. They negotiate telnet options as you connect and double every $FF byte in a file; FujiNet's telnet undoes that. Over TCP their negotiation shows as a few stray characters (`ÿû`, `ÿý`) before the welcome screen, and a file's doubled $FFs would arrive doubled.
- **TCP** for a BBS that runs on a real Atari behind a plain serial-to-network bridge (Southern Amis): raw bytes, no telnet on the other end, whatever the port. Through a telnet entry its menus look fine, but FujiNet's telnet takes each $FF in a file for a command and swallows it and the next byte: a download fails at the same block every time ("Too many errors", the XMODEM LOG showing `41 FF 42 43` arrived as `41 43`).
- **Telling which:** connect with a TCP entry and look at the first screen: stray characters before the welcome mean telnet. Or download over telnet: failing at the same block on every try means raw, so TCP. An Atari BBS can be either: Amis XE, ATASCII only, speaks telnet (its XMODEM over a TCP entry failed on the first block, the XMODEM LOG showing the telnet binary-mode request `FF FB 00 FF FD 00` and doubled $FFs; over telnet it works, 2026-11-14), Southern Amis doesn't. ATASCII alone doesn't tell.
- **Later, perhaps:** a TCP entry could notice telnet negotiation in the first bytes and say so on the status line ("this host speaks telnet: use a telnet entry"); left out for now (record 0's room).

The SSH key can be set up with FujiNet's own `N:SSH.KEYGEN://` and `N:SSH.COPYID://user:pass@host/` devicespecs. A later version of the program can offer this as a menu item ("make an SSH key for this host").

**Receive loop:**
1. Call `n_status`.
2. If bytes are waiting, read up to 255 of them (`n_read`) and run them through the emulator.
3. While nothing is waiting, poll the keyboard, and send typed keys with `n_write` (batched when several are queued).
4. `connected == 0`, or an error other than 1 or 136, ends the session and shows the reason.

The SSH protocol reports EOF as `connected = 0` with error 136.

**PROCEED instead of polling** (2026-11-11): FujiNet pulses SIO's PROCEED line while N: has something to read (`NDevice::poll_interrupt`: data waiting, the connection gone, an error), in windows of twice its interrupt rate, from 5 ms after the computer last asked for N:'s status. The terminal sets that rate to 20 ms when it connects (N:'s `Z`, `NET_SET_INT_RATE`; FujiNet-PC's default is 20, an ESP32 FujiNet's 100).
- **The kernal** (geos-atari, `kernal/irq/irq.s`): PROCEED is the PIA's CA1. Its interrupt, when a program enables it (PACTL bit 0: $3D; GEOS leaves $3C), is acknowledged (PORTA read) and sets a byte to $FF (`sioProceed`, $87ED); the SIO call area says where (version 3: the address at $905C, `drv/sio-call.inc`). Before, the IRQ handler took only POKEY's and BRK, and a PIA interrupt would have come back for ever. Nothing else in GEOS uses PROCEED, and with the interrupt off the hook never runs: disks are untouched.
- **The terminal** (record 0, `term.c`): with a version 3 SIO call it enables CA1 while connected (off on hang-up, quit, and around a desk accessory), and asks N: for its status only when the byte is set (cleared first), or once a second anyway (`SLOW_FRAMES`); while data comes it reads on at once, as before. Without (an older kernal): every 3 frames, as before.
- **The difference:** a quiet line had 17 STATUS commands a second, each an SIO transfer with the keyboard's interrupt off; now about one. Something arriving is still noticed within a frame or two of FujiNet's pulse.
- **Lost edges:** the SIO driver turns interrupts off during a transfer, and GEOS's joystick driver reads PORTA every frame (which clears CA1's flag), so a pulse during a transfer can go unseen; FujiNet pulses again while there's something to read, and the one-second poll is there anyway.
- **Tested** in atari800 + FujiNet-PC (atari800 7.2.1 passes NetSIO's PROCEED to its PIA's CA1): a server's line sent after 8 quiet seconds was asked for 60 ms later (the next fallback poll would have been a second later), and its closing the connection 45 ms later; 7 STATUS commands in 7 quiet seconds (polled: about 115). atari800 takes CA1's active edge from PACTL bit 0 rather than bit 1, and FujiNet-PC's NetSIO names the levels the other way round; with pulses either edge serves.

## Screen

- **Screen memory:** GEOS's Atari screen is linear at `$A038`, 40 bytes per line, 200 lines. A 4×8 cell is one nibble wide on 8 consecutive lines.
- **Drawing:** a character is 8 masked nibble writes. The terminal draws straight into screen memory in assembly, not through GEOS `PutChar` (too slow for 80 columns).
- **Font:** Ice-T's VT100 font `fonts/vt.fnt` (Ice-T by Itay Chamiel, GPL-3.0, <https://github.com/itaych/Ice-T>).
  - Layout: 1024 bytes, 128 characters × 8 bytes in Atari internal order (ASCII 32–95, then 0–31, then 96–127). Each glyph is 4×8 and stored twice, once in each nibble.
  - `tools/mkvtfont.py` converts it to a 128×8 table in ASCII order (left nibble only), plus the DEC special graphics characters (VT100 line drawing, `ESC ( 0`) for codes 95–126.
  - The credit goes in the README and the program's info box. geos-fujinet is GPL-3.0, so the licences match.
- **Attributes:** inverse comes from XOR-ing the glyph; underline replaces line 7 with $F; bold is drawn as inverse or ignored (an option). Blink is ignored.
- **Scrolling:**
  - Hi-res ANTIC DMA takes about 40% of the CPU, so copying memory for a full scroll takes ~90 ms.
  - Instead, the terminal installs a display list of its own (`scr_open`) with an LMS on each of the 200 lines. A scroll (or a DECSTBM region scroll) rotates the rows' addresses in a table, rewrites the moved rows' LMS addresses, and clears one row: ~11 ms.
  - The rows are then out of order in memory, so before GEOS draws anything (menu, dialog, desk accessory, quit), `scr_close` swaps them back into order and restores GEOS's display list (`$C026`, checked by its first bytes; if it isn't there, scrolling falls back to copying).
  - The display list can sit above $4000: GEOS's 130XE bank values keep ANTIC on main memory (PORTB bit 5 set).
- **Shadow buffer:** an 80×24 character buffer (1920 bytes) plus an attribute buffer (1920 bytes) let the screen be redrawn after a menu or dialog, and they are needed for VT100 insert/delete line and character.
  - Memory: the program sits at $0400–$5BFF and FREE_RAM is $6000–$7FFF. (Since the VLIR split: record 0 at $0400–$3FFF, the overlay at $4000–$5FFF, the C stack at $7400.)
  - The buffers and the font (1K) go in FREE_RAM, leaving 4K for the receive buffer and the phone book entry.
- **Cursor:** an inverted cell, blinking driven by the GEOS main loop's process timer. Cursor shape (block or underline) is an option.
- **Status line** (line 24): connection name, emulation, `ONLINE` / `OFFLINE`, and the HELP hint.

## Colours

The Atari's hi-res mode (ANTIC F) draws the text in the background's hue, so only the brightness of the text can differ. The colours are set in the options dialog (Colour, Background, Text, reset). OPTION+b/B/l/L/f/F/r did it from the keyboard until 2026-11-11, dropped to make room for the user's language's letters in record 0.

GEOS runs with the OS ROM off and no shadow registers, so the colours go straight to GTIA: COLPF2 ($D018) for the background and COLPF1 ($D017) for the text brightness. GEOS's own colours ($9A, $94; `kernal/hw/displaylistinit.s`) are written back when the terminal quits. The colours are saved per phone book entry.

## Keyboard

- **CTRL keys:** GEOS's keyboard table maps CTRL+letter to the plain letter (`kernal/keyboard/keyboard2.s`, `KbdDecodeTab_CTRL`), so CTRL+C arrives as "c". POKEY's `KBCODE` ($D209) still holds the last key with bit 7 = CTRL, so the terminal's key handler reads it. CTRL plus a letter or `@ [ \ ] ^ _` sends the control code.
  - **Check in the feasibility step:** that `KBCODE` is still that key when `keyVector` runs (the kernal reads it in the keyboard IRQ, and the main loop runs soon after).
- **Arrows:** CTRL+arrow (the kernal's KEY_UP/DOWN/LEFT/RIGHT) sends `ESC [ A`.. (VT100; `ESC O A`.. in application cursor mode) or CTRL+K/J/H/L (ADM-3A).
- **Other keys:**

| Atari key | Sends |
|-----------|-------|
| ESC | ESC ($1B) |
| RETURN | CR, CR+LF, or LF (option) |
| DELETE (BACK S) | DEL ($7F): delete left in WordStar, RunCPM and Linux; SHIFT+DELETE sends BS ($08). The terminal menu swaps them. |
| TAB | TAB |
| CTRL+1..4 | PF1..PF4 (`ESC O P`..`ESC O S`), VT100 only |
| CTRL+RETURN | LF |
| OPTION+C | ^C, and the output still on its way skipped (step 5) |
| SELECT+letter | the user's language's letter (below) |
| A CX-85 keypad in port 2 | VT100's keypad (step 5) |
| HELP or OPTION+M | the terminal menu |
| CAPS | caps lock toggle (the kernal's RUN/STOP code) |

- **The four characters the Atari keyboard lacks** (the font has them all):

| Character | Ice-T's keys | Mnemonic keys |
|-----------|--------------|---------------|
| `{` | CTRL+9 | OPTION+[ |
| `}` | CTRL+0 | OPTION+] |
| `` ` `` | CTRL+7 | OPTION+' |
| `~` | (Ice-T: the Inverse key, which GEOS ignores) | OPTION+^ |

  - CTRL+9 and CTRL+0 arrive as "9" and "0" with KBCODE's CTRL bit set (key codes $30, $32).
  - GEOS gives CTRL+7 as KEY_F7.
  - OPTION+key arrives as key|$80.
  - To check with a real keyboard: OPTION+SHIFT+key (OPTION+[ and OPTION+^).


## Emulation

**ADM-3A** (simple, and what most CP/M programs expect):
- Cursor moves CTRL+H/J/K/L.
- CTRL+Z clears the screen; CTRL+^ (RS) homes the cursor.
- `ESC = row+32 col+32` positions the cursor.
- Plus the common Kaypro/ADM-31 extras (`ESC T`/`ESC Y` clear to end of line/screen, `ESC E`/`ESC R` insert/delete line, `ESC B0`/`ESC C0` inverse on/off) where cheap.

**VT100:** the subset that `vttest`'s first screens, `vi`/`vim`, `nano`, `less`, `top` and `htop`, `tmux` and `mc` need:
- **cursor:** CUP/HVP, CUU/CUD/CUF/CUB, IND/RI/NEL, DECSC/DECRC;
- **erasing:** ED, EL;
- **attributes:** SGR 0/1/4/5/7 (colours ignored);
- **scrolling:** DECSTBM;
- **insert and delete:** IL/DL, ICH/DCH, ECH (VT102, but every terminfo for "vt100" users expects them);
- **modes:** DECCKM, DECAWM, DECOM; IRM; LNM;
- **character sets:** G0/G1 with `ESC ( 0` line drawing, SO/SI;
- **reports:** DA (`ESC [ c` → `ESC [ ? 1 ; 0 c`) and DSR (cursor position report);
- **tabs:** HTS/TBC and tab stops;
- **bell:** BEL → a POKEY beep, or a screen flash (option).

The parser is a state machine driven one byte at a time (ground, ESC, CSI with up to 8 parameters, charset select). Unknown sequences are dropped whole.

## Menu (HELP or OPTION+M)

A GEOS menu bar is drawn over the status line and the top of the screen while it's open, and the screen is redrawn from the shadow buffer afterwards. It also opens with a mouse click on the status line.

- **geos:** about (credits Ice-T), desk accessories.
- **file:**
  - phone book;
  - disconnect;
  - capture to a geoWrite / text file (later);
  - quit.
- **terminal:**
  - ADM-3A / VT100;
  - local echo;
  - RETURN sends CR / CR+LF / LF;
  - received LF also does CR;
  - DELETE sends BS / DEL;
  - line wrap;
  - bell beep / flash;
  - cursor block / underline;
  - strip the 8th bit;
  - colours (opens a small dialog doing the same as the OPTION keys);
  - receive file (XMODEM)..., send file (XMODEM)... (record 6: "File transfer module").
- **send:** BREAK (telnet `IAC BRK`), the stored password, CTRL+C.
- **help:** keys... (the phone book's menu has it too): a dialog of the keys the terminal adds (`term/help.c`, record 3). Its rows are a table: the characters the keyboard lacks (`` { } ` ~ ``), the user's language (SELECT+letter, and in words the keys that aren't the letter's own: Polish SELECT+x for ź, Czech SELECT+2 and ; for ě and ů), what's sent (OPTION+C, CTRL+1–4, CTRL+RETURN, SHIFT+DELETE), the menu (HELP/OPTION+M), moving a phone book entry (OPTION+up/down; CTRL+arrows, the Atari's own arrow keys, went for its row). The language's letters can't be listed there: GEOS's system font hasn't got them.

## Phone book

- **The screen:** the first one, a table like the Store's: name, type, host, user.
  - Buttons: connect, new, edit, delete.
  - Double-click an entry to connect.
- **The data file:** `FujiNet Phonebook`, a GEOS data file on the program's drive, with the creator class "FujiTerm V1.0".
  - One record per entry, of about 160 bytes:
    - name (20), type, host (64), port, user (32);
    - password mode and data (see below);
    - emulation, option bits;
    - background, text and background-brightness colours;
    - telnet auto-login prompts (2 × 8 characters: their ends).
  - The file holds up to 64 entries. The first entry is the built-in "CP/M (RunCPM)", which can be edited but not deleted.
- **The edit dialog:** a GEOS dialog box with text fields. The password field is masked, with the "show password" checkbox from WiFi Setup (`wifi.c` passDialog), moved to `common/`.
- **Telnet and TCP auto-login** (optional per entry): wait for the user prompt text (default "ogin:", set per entry), send the username and CR, then wait for the password prompt (default "assword:") and send the password and CR. It gives up after 20 seconds, leaving the session as it is.

## Passwords

Each phone book entry has a password mode:

1. **Ask when connecting** (default): nothing stored. The masked password dialog appears on connect (telnet auto-login and SSH both use it).
2. **Saved, encrypted with a master password:** available only after a master password is set in the phone book's "options" menu.
3. **No password:** for SSH key login, or BBSes that ask for it on screen.

There's no "saved in plain text" mode.

**Mode 2 encryption** (option A from the design discussion). All hashing is done by FujiNet's HASH commands ($C8 input, $C7 compute, $C6 length, $C5 output; SHA-256 = algorithm 2), so the 6502 does no cryptography itself.

- **Master password:** asked once per program run and kept only in memory (cleared on quit). It is never stored.
- **Salt:** 16 random bytes made once when the master password is set (`RANDOM_NUMBER` $D3 called several times). They're stored in the phone book's header record.
- **Key:**
  - K = SHA-256(salt ‖ master password), then K = SHA-256(K ‖ salt) repeated 100 times.
  - Each round is three SIO commands (hash input, compute, output), so 100 rounds take about 5 seconds, once per run; 1000 would be close to a minute. They slow down guessing on a PC only a little; their real purpose is to keep a simple dictionary list from being free.
- **Check value:** SHA-256(K ‖ "check"), first 8 bytes, stored in the header. A wrong master password is caught before any entry is decrypted.
- **Per entry:** a 4-byte random nonce N, and the ciphertext C = P XOR SHA-256(K ‖ N), for a password P of up to 31 characters (0s after it, 32 bytes).
  - A new nonce is made every time the password is saved, so a key stream is never reused.
- **Changing the master password** re-encrypts every saved entry. **Forgetting it** means resetting: the saved passwords are wiped, the entries kept.

**What this protects:** someone who copies the disk, or the phone book file, sees no passwords without the master password. **What it doesn't:**
- a weak master password against a determined attacker on a PC;
- anyone who can watch the SIO bus or the FujiNet's memory while the program runs;
- an SSH host key that isn't checked.

The README states this plainly.

**Later (option B):** FujiNet's app key storage ($DC–$DE), which keeps up to 64 bytes per key on the FujiNet's SD card, could hold the passwords off the disk entirely. It needs a creator ID from the FujiNet team.

## Program structure

- The program is a cc65 GEOS VLIR application (`apps/term/`, `term/term.h`). Records 1 to 4 take turns in one 8K overlay area, $4000–$5FFF; `load()` in `term.c` reads one in with `OpenRecordFile`/`PointRecord`/`ReadRecord` on the program's own file.
  - **Record 0 (`term.c`, `shadow.s`):** the main loop, menus, the screen copy, the FujiNet calls (`common/`), `screen.s` and the font. It ends at about $3C10 and must stay below $4000.
  - **Record 1 (`conn.c`, `pb.c`, plus its own copies of `common/uilist.c` and `common/uiwin.c`):** the connect dialog, the devicespec, the phone book's screen and file. (The password dialog, `common/password.c`, is the library's, in record 0.)
  - **Records 2 and 4 (`emu.c`, `vt.s`):** the terminal and the keys, built twice: record 2 VT100 only (`-DEMU_VT`), record 4 ADM-3A only (`-DEMU_ADM`). The session's is in memory whenever the program is connected (`EMU_REC` in `term.c`). Their public names get a prefix each (`v_`, `a_`: the Makefile's `EMU_SYMS`) so that both link, and each record starts with a jump table (`emujump.s`, segments `JUMP2`/`JUMP4` in `term.cfg`); record 0 calls those addresses (`emucall.s`). The PC test harness builds `emu.c` with neither, both emulations chosen by `emul` as before.
  - **Memory:**
    - The C stack is in FREE_RAM, $7400–$77FF, after the display list (`term/term.cfg`, cc65's `geos-cbm.cfg` with the stack moved). That leaves $7900 for a printer driver.
    - Data (BSS) stays in record 0 even for code in records 1 and 2, so it survives the switches.
    - Code in records 1 and 2 can call record 0, but not each other.
  - **Build:** `grc65` runs in the Makefile, not through cl65, since cl65 would write its header over `term/term.h`. Each record's files are compiled with `--code-name OVERLAYn --rodata-name OVERLAYn`.
  - **cc65's `geos-cbm.cfg` miscounts record 0** when the INIT segment (17 bytes from cc65's library) is in it. grc65's record table gives record 0's length as end − start − BSS, but INIT isn't in the file either. Once those 17 bytes crossed a 254-byte block, every later record was read from the wrong block (`geosimg.py`: "record 2 is cut short"). `term.cfg` puts INIT in the file, as DATA.
- **apps/common is a library** (`build/<platform>/common.lib`), so each program links only the modules it uses. The list widget is in `common/uilist.c`. This dropped the terminal by about 5K (no prefs, no list) and FConfig by 5K. `memset.s` is still linked as an object so it wins over cc65's.
- **Assembly:** `term/screen.s` has the drawing, scrolling, cursor and the glyph table; `term/vt.s` has the parser if C turns out too slow (measured in the feasibility step).
- **Ice-T font:** converted at build time by `tools/mkvtfont.py`, so only the converter and a pinned copy of `vt.fnt` (with its licence note) live in the repo.

## Feasibility step

The test program is `apps/term/termtest.c` (`make -C apps termtest`). It ran as DESK TOP in atari800 + FujiNet-PC v1.5.1-37 (PAL, HSIO index 3) on 2026-11-08.

- [x] **Connections,** all through `net.c`'s `n_open`/`n_status`/`n_read`/`n_write`:
  - `N:CPM://` brings up "RunCPM Version 5.8 (CP/M 2.2 60K)" and the `A0>` prompt (needs `/CPM/A/0/` on the SD card);
  - `N:TELNET://host:2323/`: text arrives and typed text reaches the server;
  - `N:SSH://user@127.0.0.1:2222/?term=vt100&cols=80&rows=24` logs in with the SD card's key, and `echo $TERM; tput cols lines` answers `vt100 80 24`.
- [x] **CTRL keys:**
  - The test program sends CTRL+letter when POKEY's `KBCODE` has bit 7 set and its key is that letter's (a table of the 26 letters' key codes).
  - Checked with a real keyboard in atari800 (2026-11-08): CTRL+C sends $03.
  - Keys injected into GEOS's queue by the test tools leave `KBCODE` at $FF, so those are never taken for CTRL.
- [x] **Font:** `tools/mkvtfont.py` converts Ice-T's font. All 128 glyphs, the 6 two-letter glyphs, the VT100 line-drawing set, inverse and underline display correctly.
- [x] **Speed:**
  - 1600 characters drawn from C take 34 frames (0.68 s, ~0.4 ms per character), so a full 1920-character redraw takes ~0.8 s. That is over the 0.5 s goal. To do: call the drawing from an assembly emulator loop, without C's call overhead.
  - A scroll through the display list takes ~11 ms (24 scrolls in 13 frames), against ~87 ms by copying memory.
- [x] **Colour keys:** OPTION+b/B/l/L/f/F/r, checked by hand in atari800 (2026-11-08); the test tools' screenshots are bitmap only.

**To try it in atari800** (`make -C apps termtest`, then copy `apps/build/atari/termtest.cvt` to a disk and run TermTest):
- `c` connects to CP/M, `t` to telnet on localhost:2323, `s` to SSH on 127.0.0.1:2222 (both hard-coded in the test).
- CP/M needs RunCPM's disks on FujiNet's SD card as `CPM/A/0/...`. `platforms/atari/run-emu.sh` links FujiNet-PC's own `SD/` contents (e.g. a `CPM` symlink) into the session's SD folder.
- FujiNet-PC (2026-11) hangs on exit after a CP/M session (`NetworkProtocolCPM`'s destructor), keeping its ports. `run-emu.sh` kills it after 3 seconds.
- OPTION+q disconnects; `q` quits.

## Terminal module

The program is `apps/term/term.c`, "FujiNet Term" (`make -C apps term`); it isn't on the FUJINET disk yet.

- [x] **Step 1: running in GEOS's main loop.** `appMain` reads N:, `keyVector` sends keys, `otherPressVec` handles clicks.
  - The menu opens with HELP or OPTION+M, or a click on the status line. ESC, HELP again or a click outside the menu closes it. The menus are file: connect / disconnect / quit, and geos: info.
  - The connect dialog takes `cpm`, `telnet host[:port]`, `ssh user@host[:port]` (then the masked password dialog; empty means the SD card's key), `tcp host:port`, or an `N:` devicespec as it is. A stand-in until the phone book.
  - Disconnecting from CP/M at its prompt sends `EXIT` first, so it also works with FujiNet firmware that hangs on close. The prompt is looked for on the cursor's line of the screen copy (`A0>`...), and what was typed after it is rubbed out first. A CP/M program still running when the terminal disconnects hangs such firmware (FujiNet-PC then stops answering, and GEOS can't find DESK TOP).
  - The status line shows the connection and "HELP: menu"; the cursor blinks (an inverted cell).
  - Keys:
    - DELETE sends BS, SHIFT+DELETE sends DEL;
    - CTRL+letter is read through KBCODE;
    - ESC; arrows as VT100 cursor keys;
    - `{ } ~` and backquote as planned (CTRL+9/0/7, OPTION+[ ] ' ^).
  - Tested in atari800 + FujiNet-PC: connect to CP/M, `dir`, DELETE, menu open and closed, file → disconnect, file → quit.
- [x] **Step 2: the screen copy.** The 80×24 characters and attributes are kept in FREE_RAM ($6000, in row slots that scrolling turns round like the screen's). They redraw the screen after a menu or dialog. The display list moved to $7000.
- [x] **Typing speed.** During an SIO transfer the keyboard interrupt is off, so polling FujiNet on every main-loop pass lost keys.
  - Keys now go into a 32-byte buffer, sent in one write per poll.
  - FujiNet is asked about received data every 3 frames while the line is quiet, and at once while data is coming; a key's echo comes with the next poll.
  - geos-atari's kernal (big-sio) now catches a key pressed during a transfer from KBCODE, and repeats held keys.
- [x] **The VLIR split** (see Program structure). Tested in atari800 + FujiNet-PC:
  - connect to CP/M (record 1, then 2) and `DIR`;
  - `ssh` to a host that isn't there (the password dialog from record 1, then the error);
  - connect again to CP/M.
- [x] **Step 3: ADM-3A** (`emu.c`, record 2), for every connection until VT100 is done.
  - **What it does:**
    - ^H/^J/^K/^L move, ^Z clears, ^^ homes, and `ESC = row col` positions the cursor.
    - The Kaypro/ADM-31 extras: `ESC T` and ^X clear the line, `ESC Y` and ^W clear the screen, `ESC *` clears the screen, `ESC E`/`ESC R` insert and delete a line.
    - `ESC B n`/`ESC C n` set and clear inverse (0), underline (3) and the cursor (4).
    - Writing in the last column leaves the cursor there; the next character goes to the next line, and a control character or cursor move cancels that. WordStar (installed for an ADM-3A with AUTO NEW LINE off) writes a mark in the bottom right corner, and an immediate wrap scrolled its whole screen up a line.
    - `ESC [ ... letter` sequences are dropped whole, since hosts send some whatever TERM says (bash's bracketed paste).
  - In ADM-3A mode the arrows send ^K/^J/^L/^H. The status line shows the emulation.
  - **Tested in atari800 + FujiNet-PC:**
    - a test pattern over `tcp`, covering every code above;
    - the arrow keys' codes, read back by the server;
    - vim over SSH with `TERM=adm3a`: opening a file, `dd`, `O`.
    - WordStar 3.30's screen (installed for the Lear Siegler ADM-3A): its output recorded from RunCPM on the PC and played back over `tcp`.
  - **Testing note:** emushot's PNGs show screen memory in order, not what ANTIC shows through the terminal's display list. After a scroll or insert, use `--mem` and render the dump through the display list (the scratch `dlshot.py`).
- [x] **Step 4: VT100** (the list in Emulation, `emu.c`), with the drawing in 6502 code.
  - **Emulation:**
    - CP/M connections start in ADM-3A; telnet, SSH and TCP start in VT100, and SSH asks for `term=vt100`.
    - The terminal menu switches between the two at any time.
    - The arrows send `ESC [ A`…, or `ESC O A`… in cursor key mode.
    - Replies (device attributes, cursor position) go back with the keys (`tx()` in `term.c`).
    - BEL beeps on POKEY channel 1 for a few frames.
    - Changing to 132 columns isn't supported, but `ESC [ ? 3 h`/`l` clears the screen as a VT100 does (vttest relies on it).
  - **Speed:**
    - Runs of printable characters go through `vt.s`'s `emu_text`: the row of the screen copy is found once, and characters in even columns are drawn in pairs, a whole byte at a time with no read-back.
    - `shadow.s` draws ranges of cells for erasing, inserting and redrawing.
    - Inserting or deleting n lines rewrites the display list once (`scr_count` in `screen.s`).
    - 16,200 bytes of text over `tcp` took 42.1 s before, 11.3 s now (about 1,430 characters a second).
  - **cc65 2.19 miscompiles** `par[n] = r > 24 ? 255 : r * 10 + (c - '0');` with `-O`: it reads `r` from the wrong place on the C stack. The code there is written another way, with a comment.
  - **Tested** in atari800 + FujiNet-PC, each screen of the Atari's screen copy compared with a native build of `emu.c` fed the same bytes (`platforms/atari/tests/term`, its README):
    - vttest 2.7: tests 1 (cursor movements), 2 (screen features), 3 (character sets) and 8 (VT102 insert/delete), recorded on the PC;
    - vim, less, nano and top, recorded on the PC;
    - the ADM-3A test pattern and WordStar's screen, in ADM-3A mode.

    Every screen matched. The native screens were read against what vttest says each should show; the 132-column screens are wrong as expected.

    Live over SSH: vim, less and bash. The arrow keys' codes, and the replies to `ESC [ c` and `ESC [ 6 n`, were read back by a test server.
- [x] **Step 5: the rest of the keyboard.**
  - **PF1–PF4:** CTRL+1 to CTRL+4 send `ESC O P` to `ESC O S` (VT100).
  - **CTRL+RETURN** sends LF.
  - **The terminal menu's "DELETE sends BS / DEL"** swaps what DELETE and SHIFT+DELETE send.
  - **The CX-85 numeric keypad** in joystick port 2 (`keypad()` in `emu.c`, called from `poll()`) is VT100's keypad. The port values are from the Altirra Hardware Reference Manual, 7.7.
    - **Reading it:** a key holds the trigger (TRIG1) low. On a new press the pots are scanned (POTGO), and two frames later the stick's four bits (PORTA 4–7) give the key; paddle B (POT3) tells ESCAPE (228) from 0 (1). A held key is sent once.
    - **VT100:** ESCAPE, NO, DELETE and YES (its left column) are PF1–PF4. The digits, minus, period and +/ENTER are typed as they are (ENTER as CR), or send `ESC O p`…`y`, `ESC O m`, `ESC O n`, `ESC O M` in the keypad's application mode (`ESC =`, back with `ESC >`). The CX-85 has no comma key.
    - **ADM-3A:** ESCAPE sends ESC, DELETE what DELETE sends, YES and NO `Y` and `N`.
    - **Tested** on the PC (`platforms/atari/tests/term`: `build/emu --keypad` fakes the port values for each key, in all three modes). In atari800, which has no CX-85, nothing is sent with port 2 empty. **Still to try on a real CX-85:** that the four bits are in the order the manual's table gives (PORTA bit 7 first), and that POT3 reads 228 for ESCAPE.
  - **OPTION+C, interrupt and skip:**
    - It sends ^C, then throws away what arrives, up to the host's echo of the ^C. A Unix tty puts `^C` in its output where it took the ^C: everything before is the old output, everything after is the answer.
    - Drawing goes on from that `^C`. With no echo (a raw-mode program, a BBS), it stops discarding once the line has been quiet for half a second.
    - Then the parser, attributes and character set are reset.     - For a long listing from a fast host: the rest of it was sent long before the ^C got there, so plain ^C only stops it after it has all been drawn. It's a key of its own, like BSD's ^O (discard output) and telnet's "abort output": ^C stays as it is for full-screen programs (vim, less), where throwing away their output would leave the screen half drawn.
  - **Tested** in atari800 + FujiNet-PC:
    - a server sends a 32K listing and answers ^C with `^C`, a line and a prompt. Twice, the listing stopped, then `^C`, the line and the prompt were drawn;
    - the keys' codes (PF1–PF4, LF, DELETE both ways) were read back by a test server.

    In one other run FujiNet-PC stopped answering in the middle of the discarding. It didn't happen again in two more.
- [x] **Step 6: options and desk accessories.**
  - **The options dialog** (terminal → options…, `opts.c` in record 1): a row per option, clicked to change it.
    - Emulation (this connection only: CP/M starts in ADM-3A, the others in VT100);
    - RETURN sends CR / CR+LF / LF; DELETE sends DEL / BS;
    - the bell beeps, flashes the screen (its colours turned round) or does nothing;
    - a block or underline cursor;
    - local echo (RETURN shown as a new line);
    - a received LF also goes to the left margin;
    - wrap after the last column (VT100's starting DECAWM);
    - stripping the 8th bit.

    A key click was tried and taken out: made in the main loop, it came when the key was handled, late during an SIO transfer or a redraw, and didn't match the typing. A real one would be in the kernal's keyboard interrupt.
  - **OK saves** them and the colours (the OPTION keys) to "Terminal Prefs", a 12-byte data file read at start-up. Per phone book entry when there is one.
  - **Its icon** (`apps/icons/termprefs.txt`): a page with a small terminal screen and two options. The apps' "FujiNet Prefs" has one too (`apps/icons/prefs.txt`: options and sliders). `tools/mkicon.py array` makes them C arrays for the header block the program writes.
  - **Desk accessories:** the disk's desk accessories (up to 8) are in the geos menu, found at start-up.
    - GEOS keeps the program's memory (the swap file) and vectors meanwhile, and the screen is redrawn after.
    - The frame counter is stopped while one loads: it's in the memory GEOS saves and reads back to check, and its changing made that check fail (WR_VER_ERR, $25).
    - The connection isn't read meanwhile: FujiNet holds what arrives.
  - **Memory:**
    - cc65's library routines for files and dialogs are in record 0 even when only record 1 calls them, and record 0 ran over.
    - The program's own C files' zeroed data is now in FARBSS at $7800–$7BFF (`--bss-name FARBSS`, `term.cfg`), cleared by `main`. The library's stays in BSS.
  - **Tested** in atari800 + FujiNet-PC:
    - Calendar opened from the geos menu and closed;
    - the dialog: CR+LF and local echo set and used, the file written and read back at the next start, the emulation switched while connected;
    - vttest test 1 played back again.

    In the PC harness (`OPTS=`): LF to the left margin, strip, wrap off.
  - **The send menu** (BREAK, the stored password, CTRL+C) is left for the phone book: telnet's BREAK (`IAC BRK`) can't go through N:TELNET as data (FujiNet would double the $FF), and there's no stored password yet.

- [x] **UTF-8 (VT100).**
  - **Why:** a host with a UTF-8 locale sends UTF-8 whatever TERM says. apt 3.0's progress bar is `█` and `▏`; dropped, its line came out shorter than apt reckoned and left `]`s behind at each update.
  - **What it does:** each character is one cell, in the nearest glyph:
    - box drawing (U+2500–257F) as the line drawing set;
    - `█`–`▋` as an inverse space; `░ ▒ ▓ ▀ ▄` as the checkerboard;
    - Latin-1 letters without their accents, and its symbols (`£ ° ± ·` from the line drawing set);
    - dashes, quotes, `…`, bullets, arrows, `≤ ≥ ≠ π €`;
    - others `?`, and `??` past U+FFFF (emoji: two columns to the host).
  - **Tested** with an apt-like progress line and a sample of each kind: the PC harness, and the Atari's screen copy compared with it.

**Memory** (after the cleanup below, the login prompts, help -> keys..., and ADM-3A in a record of its own):
- Record 0 ends at $3DC5 (limit $4000: **570 bytes left**).
- Records 1 to 4 have 8K each: record 1 (connecting, the phone book) 6.3K (1.7K left); record 2 (VT100) 7.0K (**1.0K left**, was 212 bytes with ADM-3A in it); record 3 (the dialogs, the encryption, help) 7.7K (280 bytes left); record 4 (ADM-3A) 3.4K (4.7K left).
- FARBSS (the program's zeroed data) is 1,424 bytes of its 2K (620 left).

**Cleanup** (after the phone book):
- `common/fujinet.c` split: the FujiNet device's commands (`fujinet.c`), N1:'s (`net.c`) and HTTP (`http.c`) are modules of their own, so a program links only what it calls. The terminal calls only N1:, and record 0 lost 1.7K. `ui_wrap` went to `common/uiwrap.c` (Headlines and Weather).
- The password dialog is linked once, in record 0, instead of a copy in record 1 and another in record 3 (`ui_ask_password3`).
- One function writes a whole data file (`common/datafile.c`, `save_data`): FujiNet Prefs, Phone Book and Terminal Prefs. One checkbox (`ui_checkbox`) for the three dialogs that have them.
- `term.c`: `hangup` takes care of the cursor, `disconnect` puts the terminal's screen back itself, one "Disk error" message, the default colours in one place (`reset_colors`, `show_colors`).
- FARBSS: `scr_close` swaps rows through 64 bytes, not 320; "send password" opens the sealed password where it is, not in a copy of a whole entry.

**GEOS dialogs and the C stack:** a C function that ends a dialog box with `RstrFrmDialogue` never returns, so its locals stay on the C stack. The password dialog's key handler left its key there, and the caller then read its saved `keyVector` one byte off ($A00D: CR and $A0). Its key is static now (`common/password.c`).

**FujiNet's URL parser loses the host of `user@host` without a port** ("Hostname required"), so `ssh user@host` gets `:22`.

**cc65's GEOS `memset` is broken:** it is GEOS's `FillRam` under another name, and takes memset's arguments wrongly: it writes to the wrong place and leaves a byte on the C stack. `memset(row, ' ', 80)` filled zero page and the stack with spaces. All the apps now link `apps/common/memset.s` (from syn-ack-wire) in its place.

## Phone book module

- [x] **Stage A:** the phone book without saved passwords.
  - **The screen:** it comes first, and comes back with RETURN when offline, or file → phone book (it asks to disconnect first).
    - It's in the default colours (Terminal Prefs': GEOS's light blue unless changed), not the last session's.
    - A list (name, type, host; the Store's look); a double click or RETURN connects.
    - Menus: entry → connect, new…, edit…, delete, options…; file → connect to… (the typed dialog), quit.
  - **The file "Phone Book":** a 160-byte header and up to **23** entries of 160 bytes (term.h's `pb_entry_t`), read into the screen copy's memory while its screen is up.
    - Not 64: the screen copy (3840 bytes) is the only free RAM big enough. The terminal's screen starts again when a connection is made.
    - CP/M is the first entry, made when there's no file; it can be edited, not deleted.
  - **The entry dialog** (record 3, `pbedit.c`):
    - fields: name, type, host[:port] or devicespec, user;
    - password: asked when connecting, none (an SSH key), or saved;
    - for telnet and TCP: "Log in automatically, when these arrive:", and the two prompts (SSH logs in itself).
    - The type clicked round keeps the emulation, but for CP/M: into it ADM-3A, out of it VT100 (2026-11-12: a TCP entry set to ATASCII went back to VT100 whenever its type was clicked).
    - Type and Password are choices: boxes with an arrow at the right, clicked to go round (`choice_box` in `opts.c`). The options dialog's choices look the same.
    - Frames are drawn after their text: a GEOS string paints its characters' whole cells, over a frame.
    - TAB and the arrows move between text fields; RETURN is OK.
  - **Each entry has its own options**, set from the phone book (entry → options…) or while connected (terminal → options…, titled "Options for <name>").
    - While connected, OK changes the session's options at once and keeps them for its entry. The phone book isn't in memory then (it shares the screen copy), so they're put in the entry when it's read next: going back to it, or before quitting.
    - A "connect to…" session has no entry: its options are saved as Terminal Prefs, the defaults for new entries.
  - **The options dialog has the colours too:** Colour (GTIA's 16 hues by name), Background and Text (brightness 0–7). The screen shows them as they're clicked; Cancel puts back what was there; "reset" on the Colour row sets the colours the terminal starts with (light blue, brightness 5 and 2). (The OPTION colour keys, shortcuts for the same, were dropped for room in record 0.)
    - The text and the background are never less than 3 brightness steps apart: the keys and the dialog skip what would be too close, and `colors()` moves the text 4 steps away from a background too close to it (an old file's colours). Otherwise the text, and GEOS's menus and dialogs in the same colours, couldn't be read.
    - The pointer (player 0, peach from the kernal: lost on some backgrounds) is the background's colour XOR $88: half the brightness range away from it (always 8 steps) and the hue across the colour wheel. `set_colors` sets it with the screen's colours, the options dialog's live colours too. GEOS's colour comes back on quitting.
  - **Moving an entry** (2026-11-12): "Move entry:" and an up and a down arrow at the bottom right of the phone book's screen, or OPTION+up, OPTION+down (help -> keys lists them), move the selected entry one place and save the file. CP/M stays first: it doesn't move, and nothing moves above it. The connected session's entry, where its options go, is followed. The arrows are one bitmap (`BitmapUp`); the entries are swapped through RXBUF (free while the phone book is up), and the list's own arrow key moves the selection after them (scrolling if it must). Record 1 has about 55 bytes left after it. (Not sorting by name: an order chosen by hand is what's wanted.)
  - **Auto-login over TCP too** (2026-11-12): nothing in it is telnet's (the prompts are watched for in what arrives), and an Atari BBS reached over TCP (Telnet or TCP?, above) can be logged into. With ATASCII the answers end with the Atari's EOL, $9B, not CR. Tested: an ATASCII TCP entry, prompt "NAME?", sent `tester` $9B.
  - **Telnet auto-login:** "ogin:" is answered with the user and CR, then "assword:" with the password (asked when connecting) and CR. With no password, it stops after the user. It gives up after 20 seconds.
  - **Its prompts, per entry** (the entry dialog's last row, telnet and TCP): what's answered with the user and with the password, in place of "ogin:" and "assword:". The end of a prompt is enough, and a field holds 8 characters: a longer one typed keeps its last 8 ("Adventurer:" becomes "enturer:"). Upper and lower case match alike ("PASSWORD:"). They use the entry's spare bytes, so the Phone Book file is the same (an older entry's empty prompts are the defaults). Tested against a small server asking "What is your name, Adventurer:" and "PASSWORD:".
  - **Records:** record 1 has the phone book (`pb.c`, its own copy of `common/uilist.c`); record 3 the entry dialog with the options dialog. Code in an overlay never loads another record (it would be overwritten under itself): the phone book's menu items and keys leave `pb_action` for record 0's `poll`, which connects, opens a dialog in record 3, or quits.
  - **Memory:** cc65's printf (about 1.2K) is gone from record 0. `sprintf` was used for the status line, devicespecs and messages, now `strcpy`/`strcat`/`utoa`, in `common/ui.c` too.
  - **Tested** in atari800 + FujiNet-PC:
    - a new telnet entry with auto-login against a test login server (it got the user and password);
    - an SSH entry with the key;
    - the phone book read back from the disk;
    - back to it with a disconnect;
    - delete;
    - CP/M's options saved in its entry;
    - quick connect to CP/M;
    - quit.
  - **Fixed on the way:** a single click connected. GEOS calls `otherPressVec` for the button going down and coming up, and the list took the second for a double click.
- [x] **When a session ends,** its screen stays.
  - "--- disconnected from <name> ---" in inverse goes on its own line after the last of its output; the terminal writes it locally (`hangup` in `term.c`).
  - **Passing trouble doesn't end a session** (after two unexplained SSH disconnects while typing fast, 2026-11-11): an SIO command that still fails after the driver's retries (writing the keys, N:'s status, reading) or N:'s status with an error while it's still connected counts as trouble; 3 polls in a row of it end the session, and one that goes right clears it. Keys that couldn't be written are kept for the next poll. The host closing the connection ends it at once, as before. When it was trouble, the marker says which code: "--- disconnected from <name> (error N) ---" (138 timeout, 139 NAK, 144 FujiNet's error; others are N:'s own status codes).
  - The status line says "offline: RETURN for the phone book".
  - The next connection starts a new screen.
  - The name stays "phone book": more fun than "connections", and what a terminal of the time would have said.
- [x] **Stage B:** saved passwords, encrypted with a master password (mode 2; `crypt.c` in record 3, as in "Passwords" above, with the changes noted there).
  - **The entry dialog:** Password cycles through asked when connecting / none / saved. Saved shows a field of `*`s, or "(saved)" when one is kept and nothing new is typed. A password typed there is sealed on OK; the master password is asked for, or set first if there isn't one.
  - **The phone book's file menu:**
    - master password… sets or changes it, asked twice; changing it opens each saved password with the old key and seals it with the new;
    - forget saved passwords wipes them, and the master password; the entries are kept, asking again.
  - **Connecting** to an entry with a saved password asks for the master password the first time in a run. A wrong one is caught by the check value. The key stays in memory until quit.
  - **terminal → send password** types the connection's saved password, kept sealed while connected.
  - **Records:** record 3 has the encryption (the password dialog is record 0's). Record 0 runs the steps: a saved password is opened in record 3, then the connection is made from record 1.
  - **Tested** in atari800 + FujiNet-PC:
    - a master password set (100 rounds: 102 hash inputs, 4.6 s);
    - a password saved in a telnet entry, and auto-login with it (no prompt: the key in memory);
    - the next run: a wrong master password refused, the right one connected;
    - send password;
    - the master password changed;
    - forget.

    **Independent check:** a Python script, from the disk image's salt and the master password alone, gets the same check value and decrypts the saved password, before and after the change.

## Language module: accented letters

For users writing in a language beyond ASCII. Today UTF-8 letters lose their accents (Latin-1) or show as `?`, and can't be typed. A stripped letter is lossy where it matters: `Zażółć.txt` shows as `Zazolc.txt`, and typing what's shown gives "No such file".

- [x] **The user's language, shown exactly** (2026-11-11): Polish, Czech and German, the Atari's communities in Europe; Spanish and Portuguese perhaps later.
  - **Which:** the **language** menu (terminal -> language, and file -> language in the phone book): "as Headlines, Weather", English, Polski, Cestina, Deutsch, the one chosen marked with a `*` (the names in GEOS's system font, which has no Č). It's kept in Terminal Prefs, two bytes after the options (a file from before has none: "as Headlines, Weather"). "as Headlines, Weather" is FujiNet Prefs' `lang` (pl, cs, de), read by record 5 (`term/lang.c`) from the program's drive or else the other one (the apps' disk is usually drive A, a program being tried out drive B over TNFS); then the program's drive again. Tested both ways round in atari800 (`run_app.py --disk2`). English, other languages, or no FujiNet Prefs: none, as before.
  - **Record 5** has Terminal Prefs now (read and written; it was record 3's), with the language, and reads FujiNet Prefs into a buffer of its own (the screen copy is in use when the menu changes the language). The menu's item names are filled in by record 5 (in FARBSS); the menu itself is record 0's, as GEOS needs it in memory. A choice is made from the main loop (`PA_LANG`), after GEOS has closed its menus, and the screen is drawn again in the new letters.
  - **Submenus** (`ui_menu_fit`, every app): one column right of their parent's edge, not on it: GEOS left the shared column's line on the screen when the menus closed.
  - **The letters:** `term/font/lang.txt`, 4×8 glyphs drawn as text (Ice-T's letters with accents: two rows above lowercase; accented capitals a row shorter, so that their accents don't run into them; ů's ring three rows over a shorter u), and each language's keys. `tools/mkvtlang.py` makes `build/vtlang.h` from it, and a preview picture (`mkvtlang.py lang.txt preview.png term/font/vt.fnt`). Polish 18 letters, Czech 30, German 7.
  - **In the font:** screen.s's planes are 166 glyphs wide now, 136–165 for the language's letters (`LANG_GLYPH`), blank until record 5 copies them in; their code points and keys go in `lang_cp`, `lang_key` (FARBSS).
  - **Shown:** VT100's UTF-8 (record 2, `uput`) looks the code point up among them first; others as before (Latin-1's without their accents, the rest `?`).
- [ ] **Other characters: an option in the options dialog,** "Unknown letters" (`?` or without accents). Left for now: the options dialog has no room for a row.
  - `?`: honest, and typed back as a shell wildcard for one character (bash in a UTF-8 locale takes `ż` as one), so `vim Za????.txt` opens `Zażółć.txt` when it's the only match;
  - without accents: easier reading for text.
- [x] **Typing them:** SELECT+key sends the language's letter as UTF-8 (record 2, `key_send`; VT100 only: CP/M doesn't take UTF-8), SHIFT for capitals. The host echoes it back, and it's shown.
  - **SELECT, not OPTION:** OPTION is GEOS's command key (the Commodore key's stand-in: menu shortcuts in geoWrite and every application), so letters on it would clash with a GEOS-wide way of typing them later (geoWrite). The kernal reads only OPTION of the console keys; SELECT is free. So: SELECT+key a letter, OPTION+key a command (OPTION+C, OPTION+M).
  - **Timing:** the kernal reads OPTION from CONSOL in the keyboard interrupt, as the key goes down, and puts it in the key's code (bit 7). SELECT isn't in the code: the terminal reads CONSOL itself when it takes the key from GEOS's queue (a frame or two later; longer for a key that came during an SIO transfer), so SELECT must still be down then, as CTRL must (KBCODE). A GEOS-wide version would have the kernal read SELECT at key time too.
  - Polish (programmer's layout): SELECT+a `ą`, c `ć`, e `ę`, l `ł`, n `ń`, o `ó`, s `ś`, x `ź`, z `ż`.
  - Czech: SELECT+a `á`, c `č`, d `ď`, e `é`, i `í`, n `ň`, o `ó`, r `ř`, s `š`, t `ť`, u `ú`, y `ý`, z `ž`; and as on a Czech keyboard, SELECT+2 `ě` and SELECT+; `ů` (SHIFT: SELECT+" `Ě`, SELECT+: `Ů`).
  - German: SELECT+a/o/u `ä ö ü`, SELECT+s `ß`.
- [x] **The colour keys** (OPTION+B, L, F, R) are gone (the options dialog has the colours), for room in record 0.
- **Tested** in atari800 with `lang=pl`: Polish text from a server shown exactly (Czech beyond Latin-1 as `?`), and typed letters sent as UTF-8 and echoed (`ą Ł ż`, tested while they were on OPTION; SELECT is read from CONSOL instead, which the test tools can't hold down: to check by hand).
- **Without it:** the shell's tab completion: type up to the first accented letter, then TAB.
- **Assumes a UTF-8 host,** the default on Linux for years. ISO 8859-2 hosts would need a setting; left out unless someone needs it.
- **The host's locale:** SSH from the terminal doesn't pass a locale (FujiNet's SSH sends only the terminal type and size), so the session has the server's own: `/etc/default/locale`, set by the installer in the user's language (`pl_PL.UTF-8`, `cs_CZ.UTF-8`, `de_DE.UTF-8`). A server set up in another language, or with a `C`/`POSIX` locale, takes accented letters as unknown bytes: `export LANG=pl_PL.UTF-8` in `~/.bashrc` (or `LC_CTYPE=...` to keep its messages in English; the locale must be installed: `locale -a`). Sending `LANG` from FujiNet (libssh's `ssh_channel_request_env`, a `lang=` query parameter) was considered and left out (2026-11-11): a European user's server is already in their language.
- **Memory:** the font's 30 more glyphs cost record 0 240 bytes, the language menu about 110 more (which left about 80 bytes); record 2 (VT100) has 820 bytes left, record 3 about 500, record 5 is 2.5K.
- **Then record 0 made room** (2026-11-11): `common/ui.c` split, its window (`ui_background`, `ui_window`, `ui_text`, `ui_text_fit`, `ui_status`, and `ui_clear`, `ui_ask`, which the terminal doesn't call) into `common/uiwin.c`. The terminal compiles that into record 1, the only one with a window (the phone book), as it does the list; the other apps take it from the library as before. Record 0 lost 1.2K (the GEOS library's routines only those called went too): it ends at $3A9F, **1.4K left**. Record 1 has 520 bytes left, FARBSS 330 (`ui_text_fit`'s buffer is there now).

## File transfer module (after the phone book)

BBS file sections: XMODEM-CRC, 1K-XMODEM and YMODEM (batch, with the file's name and size), which share most of their code. ZMODEM and Kermit maybe later. It goes in a new overlay, record 3 (the protocol, a GEOS file dialog, the disk writes), started from a "transfer" menu.

- [x] **First: is the line 8-bit clean?** (2026-11-11, `platforms/atari/tests/run_netclean.py`: a test program, `tests/netclean`, reads what a server here sends and sends the same back, in atari800 + FujiNet-PC.) Every byte value, both ways, and the awkward sequences (FF FF, 0D 00, 0D 0A, 0D 0D, 00 00, XON/XOFF): **clean over both `tcp://` and `telnet://`** (526 bytes each way, exactly).
  - **Telnet:** FujiNet refuses BINARY (it answers the server's WILL BINARY and DO BINARY with DONT and WONT) and asks for nothing itself, but it carries every byte as it is: $FF doubled going out and undoubled coming in (libtelnet), and none of text mode's CR rules (CR NUL and a lone CR go through untouched). So it's binary in practice while saying it isn't.
  - **What that leaves to a real BBS:** one that takes the refusal at its word and stays in text mode could put a NUL after each CR in a file it sends (or take one out of an upload), which would spoil XMODEM's blocks; one could also insist on BINARY before it allows a transfer. To try with a real telnet BBS's XMODEM download of a known file. If it bites: `tcp://` to the BBS's port (raw, no telnet at all), or FujiNet accepting BINARY (its libtelnet option table: a firmware change).
- [x] **Download: XMODEM** (2026-11-11): terminal -> receive file (XMODEM)..., record 6 (`term/xfer.c`), in place of the terminal's record while the file comes.
  - **The name** is asked first (GEOS's text dialog; a file of that name: replace it?), then the terminal's screen comes back with the transfer on its status line: blocks, CRC or checksum, bytes, "ESC cancels". What came of it is said afterwards ("Saved: NAME, 935 bytes.").
  - **The protocol:** C (CRC-16) three times three seconds apart, then NAK (checksum: old senders); SOH blocks of 128 and STX of 1024; a block checked by its number, the number's complement and the CRC (table-driven: made at the start) or checksum; good: written and ACKed; the one before again: ACKed and dropped; bad: NAKed once the line's been quiet a second; EOT: ACKed, the file finished. Ten bad blocks in a row, a block out of order, ESC, the sender's CAN CAN, or the connection gone: cancelled (CAN CAN CAN).
  - **The file** goes on the program's drive as it comes, as the Store writes a program (`common/disk.s`: blocks allocated one at a time, the header, the directory entry, PutDirHead last; anything wrong before then: GetDirHead gives the blocks back). A GEOS data file, class "FujiTerm File V1.0", its own icon (`icons/download.txt`: a page and an arrow), "Received by XMODEM with the FujiNet Terminal." as its info. A block's data is held until the next comes, so that the last loses its ^Z padding (a file really ending in $1A loses that too: XMODEM can't tell). On a TNFS drive B (geos-tnfsd) it arrives in the PC's folder as a .cvt.
  - **Old senders:** some take the receiver's C (asking for CRC) for a NAK and send checksums anyway (rather than ignore it, as they should): every block is then a byte short of what's expected. A block that's complete but for its last byte is checked as a checksum block: if it's right, checksums from then on (2026-11-12, after Southern Amis's download stopped at "Too many errors"; `xmsend.py --old` sends that way).
  - **A BBS that isn't telnet behind port 23** (Southern Amis, 2026-11-12: a real Atari's, raw bytes): its $FF bytes aren't doubled, and through a telnet entry FujiNet's telnet takes each for a command and swallows it and the byte after it (`41 FF 42 43` arrived as `41 43`). The download went 18 blocks and failed on every try of the first block with an $FF. Such a BBS wants a **TCP** entry (raw both ways). Reproduced with `xmsend.py` without `--telnet` through a telnet entry.
  - **A failed download leaves "XMODEM LOG"** (on the program's drive: in a geos-tnfsd folder a .cvt): the last 512 bytes that came, the block it failed on among them, for a look on a PC (`xmsend.py --crnul`, a sender adding a NUL after each CR as telnet's text mode would, showed its `0D 00`s there). Not when it was cancelled with ESC.
  - **Timing:** timeouts are counted in waits for the next frame between STATUS commands, not from scr_frames: the SIO driver has interrupts off during a transfer, and asked back to back FujiNet swallowed nearly every frame's interrupt (a timeout never ended: the first try hung on a bad block).
  - **Memory:** record 6 is 7.5K of 8K (2.8K of it a block, the one before or the file's next 1K, a GEOS block, the last 512 bytes that came); the dialogs are record 8's (1K). The CRC's 512-byte table went for sending's room: `term/xfer.s` works it out a byte at a time without one (Greg Cook's routine, checked against Python's on random blocks). Record 0 about 450 bytes for both (the GEOS calls' and dialog's glue; no long numbers: the size is 16 bits and a count of 64Ks), about 175 left.
  - **Tested** in atari800 + FujiNet-PC over telnet against `platforms/atari/tests/xmsend.py` (a sender here: CRC or checksum only, 128 or 1K blocks, a block sent wrong once): CRC with 128-byte blocks and block 3 spoiled (NAKed, sent again), checksum only with 1K blocks and block 2 spoiled (C three times, then NAK): 2,500 bytes saved exactly each time (every byte value, the padding taken off), the disk checked by `geosimg.py check`; about 500 bytes a second with 128-byte blocks; ESC part way through a 20K file: CAN, nothing saved, the disk as it was. Then a real BBS: Amis XE's ATARIAI.TXT over telnet, 935 bytes exactly (2026-11-14).
- [ ] **GEOS programs from Commodore BBSes:** a downloaded Convert file (`.cvt`) is recognised and installed as the GEOS file it holds, a program, document or font (the Store's CVT installer).
- [x] **Upload: XMODEM** (2026-11-12): terminal -> send file (XMODEM)..., record 6 too. Start the upload at the other end first (Synchronet: the file section's U, a protocol, the file's name and description), or after: the terminal waits up to a minute for the receiver. The name given at the other end is the BBS's; XMODEM carries no name (a Synchronet directory may allow only some extensions, `.txt`, `.zip`).
- [x] **The dialogs, and the drive** (2026-11-12, record 8, `term/xask.c`, loaded before record 6: the file and the drive asked, then the transfer):
  - **Sending:** a list of the drive's files, a **Send** button (its own picture, drawn as GEOS's buttons are), **Disk**, Cancel, and "Drive A: its name" under the list. A double click or RETURN sends too. Nothing typed: a typed name had to match GEOS's capitals, and a file put on a TNFS drive from the PC is `NAME.cvt` there but `NAME` on the GEOS disk, which caught the first real upload.
  - **The list** (2026-11-12, second version) is read from the directory by record 8: every sequential file, GEOS's of any type and plain (non-GEOS) ones, in the directory's order, up to 144 (DESK TOP's limit), scrolled with its bar or the arrow keys. Programs and documents (VLIR) aren't listed: they can't be sent as they are. The first version was GEOS's own file list (DBGETFILES), which shows 15 files of one type. The list is the phone book's (`common/uilist.c`), a second copy built into record 8 with its public names changed (`x_list_...`, the Makefile's XLIST). Its names (144 × 17 bytes) and a directory block are in record 8's memory but not its file: their own memory area, `VLIR8B`, the overlay's last 3K (`term.cfg`). In record 8's own area they made its record table count 2.7K more than the file held ("record 8 is cut short": grc's table counts the area's bytes), so record 8's code and data are held to 5K and the linker says if they outgrow it.
  - **A fix in the list for every program:** a selection that scrolled the list lost its highlight (the list was drawn again with it inverted, and then inverted once more). Seen in the send list scrolled with the arrow keys; the phone book, Headlines (then News) and the Store had it too.
  - **Receiving:** "Receive a file by XMODEM. Save it as:", the name, the drive and Disk, and "Start the download on the BBS first, if you haven't already.": the terminal asks the sender for about 18 seconds and gives up, a BBS waits a minute or more for its receiver, so the BBS first is the order that works whenever the dialog is opened (the terminal can't know whether it has been).
  - **Disk:** the other drive (A and B), its list or name shown again; with one drive the disk is read again (another may have been put in). Two drives can hold different files of the same name, so the drive is chosen, not searched.
  - **The program's drive** is current again before record 6 is loaded and after the transfer (records are read from the program's file on the current drive): record 6 goes to the chosen drive for the transfer and back (SetDevice, OpenDisk).
  - **The file as it is:** a sequential file's chain, its bytes exactly (the last block's link says how many it holds). A VLIR file, a GEOS program or document, is turned down ("only plain files can be sent"): its records as one stream would mean nothing at the other end. Packing one as a `.cvt` so it survives the trip is for later.
  - **The protocol:** the receiver's C (CRC) or NAK (checksum) starts it, but only one that comes alone: nothing after it for half a second but more Cs or NAKs (those that piled up while the file was chosen are taken then, not later for NAKs: each would send block 1 again, and the extra ACKs would be taken for later blocks'; the last says which mode). The first Synchronet upload (2026-11-12) started on the C of "Ctrl-C" in its File menu's text and sent its blocks to the menu as commands ("Unrecognized command", Too many errors; the XMODEM LOG showed it). Tested against lrzsz's `rx` (`-c` and checksum) behind menu text full of Cs, started after the terminal waited and before: 20,003 bytes the same as sent. 1K blocks (STX) to a CRC receiver, 128 (SOH) to a checksum one and for the end of the file (less padding); a 1K block NAKed three times goes again as 128s, for a receiver without 1K. Each block until it's ACKed: NAK, or ten seconds of nothing, sends it again; ten tries, then CAN. EOT until it's ACKed (some receivers NAK the first). ESC, or the receiver's CAN CAN, stops it. A failure leaves an XMODEM LOG as receiving does (what the receiver said).
  - **N: writes of more than 256 bytes:** the Atari's SIO call takes frames of 1 to 256 bytes, and a 1K block (1,029 bytes) went as a frame of its length's low byte, FujiNet-PC sending its whole announced length, zeros after the 5 bytes. `n_write` (`common/net.c`) now writes in frames of 256, for every program.
  - **Tested** in atari800 + FujiNet-PC against `platforms/atari/tests/xmrecv.py` (a receiver here: CRC or checksum only, 1K refused, a block or the EOT NAKed once, telnet's doubled $FF undone, the result compared with the file sent): over tcp CRC (2,533 bytes: 1K, 1K, four 128s), checksum only (20 128s), no 1K with block 3 and the EOT NAKed; over telnet with block 1 NAKed (the file has $FF $FF in it); all the same as sent. A 20,003-byte file: 12 seconds, about 1.7K a second with 1K blocks. ESC part way: CAN, the receiver stopped. With the dialogs: the list's file sent from drive A, and from drive B after Disk (a file only B has); a download saved on drive B after Disk (the same as sent, both disks checked by `geosimg.py check`, drive A's untouched), the terminal going on afterwards from A. Synchronet's upload (a text file, typed name then): received.
- [ ] **Speed:** receiving with 128-byte blocks about 500 bytes a second, sending with 1K blocks about 1.7K a second (an ACK waited for each block, through FujiNet's polling). YMODEM's batch, with the file's name and size, would save typing the name at the other end.
- **Not useful here:** Atari DOS files (`.XEX`, `.ATR`) land on the GEOS disk, which Atari DOS can't read; `geosimg.py extract` gets them off on a PC.

## ATASCII: the Atari's own (2026-11-12)

For the Atari BBSes that speak nothing else (Southern Amis's "Atari/Atascii Only BBS – Change Your Terminal", 2026-11-11). Chosen as an entry's (or the session's) Emulation in the options dialog: ADM-3A, VT100, ATASCII.

- **40 columns in the Atari's own font.** ATASCII BBSes are drawn for the Atari's 40×24 screen. GEOS's screen is 320 pixels, 40 bytes a line: the 80 columns' screen memory, rows and scrolling are the same at 40, only a cell is a byte across instead of a nibble (`screen.s`: `scr_wide`, `putc40`). The status line stays 80 columns in Ice-T's font (row 24); the GEOS menu, dialogs and desk accessories work as at 80.
- **The font** is the machine's own: GEOS runs with the OS ROM out, so record 7 puts it in for a moment and copies its 1K font ($E000, the OS's internal order) when a connection starts (`atascii.s`, as syn-ack-wire's GEOS version does: no NMIs while the ROM's vectors are there, ANTIC's DMA off for a frame because GEOS's display list is in the RAM under the ROM, the self-test ROM kept out of $5000). Nothing of the ROM is in the program; an XE's font, an XL's or Altirra's, whatever the machine has.
- **Where:** the font goes where the 80 columns' attributes are (`SH_ATR`): ATASCII has no attributes (bit 7 of a character is inverse), so record 0 doesn't touch them at 40 columns: `atr_at` gives a row of 0s, `sh_draw` uses none and stops at column 40, the disconnect marker is inverse characters. The phone book overwrites the screen copy, so the font is copied again at each connection.
- **What arrives** (record 7, `atascii.c`): the screen editor's codes — $1B ESC (the next byte a glyph whatever it is: how a BBS shows an arrow), $1C–$1F the cursor (round to the other side), $7D clear, $7E back a column and blank it, $7F tab (stops every 8, $9E/$9F clear and set), $9B EOL, $9C/$9D delete/insert a line, $FD bell, $FE/$FF delete/insert a character; every other byte a glyph (0–31 the graphics, bit 7 inverse). The last column holds the cursor; the next character or EOL goes to the next line (no blank line after a full one).
- **Keys:** RETURN $9B, DELETE $7E, SHIFT+DELETE $9C, TAB $7F, the arrows (CTRL+- = + *) $1C–$1F, ESC $1B, CTRL+letter the graphics characters (1–26, as on the Atari); **OPTION+I** the Inverse key (GEOS ignores the Atari's): what's typed after it has bit 7 set, until OPTION+I again. The CX-85, SELECT's letters and OPTION+C aren't in ATASCII.
- **The options it ignores are greyed** in the options dialog when ATASCII is the emulation, and not clicked: RETURN sends and DELETE sends (it sends $9B and $7E), LF to the left margin, wrap, strip the 8th bit (stripping would lose its inverse). GEOS has no grey text: the rows' pixels are thinned to a checkerboard straight in its screen ($A038). Choosing another emulation draws them again as they are. (Record 3 has about 80 bytes left after this.)
- **Records:** record 7 as records 2 and 4 (the same seven functions, prefixed `t_`, its jump table `JUMP7`); 1.5K. Record 0: about 420 bytes (40 columns' drawing and its record 0 changes): 440 left.
- **Tested** in atari800 + FujiNet-PC against a server sending ATASCII: clear, a title, inverse text, the graphics characters 0–26, the suits, ESC + the arrows and ESC + EOL (their glyphs), a box in ATASCII's line characters, the cursor left over two characters and overwritten, a line wrapping at 40; RETURN sent as $9B, OPTION+I then b c as $E2 $E3 (echoed inverse); the menu opened and closed (the 40 columns drawn again from the copy), the host closing (the marker inverse). VT100 at 80 columns afterwards as before.

## ANSI: IBM PC characters (2026-11-14, branch cp437)

For ANSI BBSes (Synchronet, Mystic and the rest on telnet), which send the IBM PC's character set, code page 437:
box drawing in single and double lines, the shades and half blocks, accented letters, Greek and maths. Ice-T
drew them with its `fonts/vtibm.fnt`; the terminal now does too.

- **A character set for VT100, per phone book entry:** the options dialog's Emulation row has a second box,
  **Intl** (as before: what arrives from 128 on is UTF-8, shown in the user's language's letters and the nearest
  glyphs) or **ANSI** (each byte from 128 on is one code page 437 glyph). Greyed for ADM-3A and ATASCII. Kept in the
  entry's last byte (its spare: 0, Intl, in the entries saved before); a quick connection is Intl. The status line
  says ANSI for an ANSI session.
- **The font's upper half is loaded, not built in:** glyphs 0–127 (ASCII, line drawing) stay in record 0; 128–255
  are a 512-byte table (`_vt_hi`, two glyphs to a byte) that record 5 fills when a connection's set isn't the one
  there (`font_load`, `lang.c`): Ice-T's IBM PC glyphs for ANSI, or for Intl the two-letter control glyphs and the
  user's language's letters (from 136, as before). So the diacritics are back with the next Intl connection, and
  the IBM set costs record 0 nothing but the table. Changing the set in a session clears the screen, as changing
  the emulation does.
- **Drawing:** an upper glyph is unpacked into a slot of the lower table's planes (byte 128 of each, its nibble in
  both halves) and drawn as before (`screen.s`'s `unpack`); ASCII is drawn as fast as before (vt.s's pairs don't
  see upper glyphs).
- **ANSI.SYS's ways, for an ANSI session only:** ESC[2J homes the cursor too; a background colour (SGR 41–47) is
  shown inverse, black or the default (40, 49) not, so a BBS's coloured bars and menus stand out on the monochrome
  screen. ESC[s and ESC[u were there already. Not done: CP437's glyphs for 1–31 (few BBSes print them), the cursor
  wrapping at once after column 80 (VT100's pending wrap draws the same for art that doesn't count on it), 25 lines.
- **Typing a language's letters** (SELECT+key) in an ANSI session sends its code page 437 byte, or the letter
  without its accent when 437 hasn't got it (Polish and Czech mostly: ł as l); `mkvtlang.py`'s `lang_437s`.
- **Room:** record 0 had 175 bytes left, not the 570 noted above. The table and `unpack` cost about 330; made up
  by `save_data` (`common/datafile.c`) linked into records 5 and 6, its only users (6's named `x_save_data`), and the
  colours' steps moved into `opts.c`. help -> keys... moved from record 3 to record 5 (room for the dialog's box).
  The phone book is saved by record 5 too (`pb_store`): record 1's `pb_saved` only sets `pb_dirty`, and term.c's
  poll loads record 5, saves, and loads record 1 again (record 1 calling save_data, now record 5's, had jumped
  into its own code: "Error near $5B1B" after an entry's options). Left: record 0 16 bytes, record 1 about 200,
  record 2 about 720, record 3 about 450, record 5 about 4K. A call from one overlay into another's code is the
  thing to look for after moving code: each overlay object's imports against the other overlays' exports
  (`od65 --dump-imports`), only FARBSS's variables shared.
- **Tested** in atari800 + FujiNet-PC (`platforms/atari/tests/term/playback.py`, its screen copy the same as the
  PC build's): an ANSI test screen (ESC[2J home, a double-line box round a blue title shown inverse, the shades,
  half blocks, single lines, accented letters, all 128 upper glyphs, ESC[s/ESC[u) from an entry set to ANSI, and
  switched to ANSI in the options dialog mid-session; Intl with Polish letters as before; ADM-3A. An entry's
  options changed on the phone book screen, saved (the entry's byte on the disk). Synchronet 3.22 (telnet,
  a Raspberry Pi): it takes the terminal for "80x24 CP437 / ANSI" and sends 437, its logo's shades, the main
  menu's boxes and its ■ all as on a PC. In Intl it takes it for UTF-8 (its test character one column wide):
  shown in the nearest glyphs, ■ and a few others as ?.

## Intl: Western Europe's letters (2026-11-14)

The Intl set had only the user's language's letters (Polish, Czech, German); every other accented letter was shown
without its accent. The font's upper half had 92 of its 128 glyphs blank in Intl, so they now hold Western
Europe's letters, always, whatever the language:

- **Which:** Latin-1's letters but Icelandic's Ð Þ ð þ (still D, P, d, p), and Œ œ Ÿ € ¡ ¿ « »: 66, for French,
  Spanish, Italian, Portuguese, Catalan, Dutch, Danish, Norwegian, Swedish, German. £ ° ± · were VT100's line
  drawing glyphs already. 26 glyphs left.
- **Drawn:** Ice-T's IBM PC glyphs where code page 437 has the letter (34 of them, and ¡ ¿ « »: as ANSI shows
  them), `font/west.txt` for the rest (28, drawn in their style: an accented capital 4 rows high under its accent,
  as Ice-T's Ä and Ü; O 5). `tools/mkvtfont.py hi` builds the whole Intl set (512 bytes, record 5) and emu.c's
  `latin1` table (each U+00A0-00FF's glyph number: a slot, an ASCII stand-in, or a line drawing glyph).
- **With a language:** its letters (136-165, the high halves of pairs 8-37) are put over the set by `font_load`,
  keeping the low halves (200-229: Western letters). A language's letter comes first (`uput`), so Czech's é is
  Czech's. Typing them is still the language's (SELECT+key).
- **Room:** record 2 +62 bytes (about 660 left), record 5 +470 (about 3.3K left), record 0 nothing.
- **Tested** in atari800 + FujiNet-PC: French, Spanish, Portuguese, Danish, Swedish, German, Italian, Dutch, € £
  « », every capital and small letter; the same as the PC build; and with Polish as the language, its letters and
  the Western ones both.

## Later

- Session capture to a text file, and paste from the GEOS text scrap.
- Text downloads as geoWrite documents.
- SSH key setup from the menu (`SSH.KEYGEN` / `SSH.COPYID`).
- Option B password storage in FujiNet app keys.
