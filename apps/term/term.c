/*
 * FujiNet Terminal for GEOS: CP/M (FujiNet's RunCPM), telnet, SSH and TCP through FujiNet's N: device, on an 80x24
 * screen of 4x8 characters (screen.s). The design and what's done: docs/terminal.md.
 *
 * The terminal runs in GEOS's main loop: appMain reads what arrived, keyVector sends keys. The screen is the
 * terminal's own (screen.s's display list) except while a menu or dialog box is up: suspend() gives GEOS its
 * screen back, resume() takes it again and redraws the 80x24 characters from the copy kept here (shadow).
 */

#include <geos.h>
#include <string.h>
#include <stdio.h>
#include "fujinet.h"
#include "ui.h"
#include "screen.h"
#include "term.h"
#include "termres.h"            /* grc65's OVERLAY_ADDR, OVERLAY_SIZE */

#define VERSION "0.1"

#define AUDC1 (*(volatile unsigned char *)0xd201)

unsigned char srow[ROWS];
unsigned char cur_r, cur_c, cur_attr, wrap_next;
static unsigned char cursor_shown, suspended;
static unsigned blink_at;
static unsigned char hue = 9, bglum = 10, fglum = 4;

static unsigned char online;
unsigned char kind, emul, del_bs, skipping;
unsigned bell_at, skip_at;
unsigned char skip_caret;
char name[40];
char line[64];

static void suspend(void);
static void resume(void);

/* the screen copy */

unsigned char *chr_at(unsigned char r)
{
    return SH_CHR + srow[r] * COLS;
}

unsigned char *atr_at(unsigned char r)
{
    return SH_ATR + srow[r] * COLS;
}

void draw_cell(unsigned char r, unsigned char c, unsigned char inv)
{
    scr_row = r;
    scr_col = c;
    scr_attr = atr_at(r)[c] ^ inv;
    scr_putc(chr_at(r)[c]);
}

unsigned char cursor_off;              /* the terminal hid it (emu.c) */

static void cursor(unsigned char on)
{
    if (cursor_off)
        on = 0;
    if (on == cursor_shown || suspended)
        return;
    cursor_shown = on;
    draw_cell(cur_r, cur_c, on ? A_INVERSE : 0);
}

static void status(void)
{
    unsigned char i;
    const char *s = line;

    if (online)
        sprintf(line, " FujiNet Terminal   %s   %s", name, emul == E_VT100 ? "VT100" : "ADM-3A");
    else
        strcpy(line, " FujiNet Terminal   offline: RETURN connects");
    scr_attr = A_INVERSE;
    scr_row = STATUS_ROW;
    for (i = 0; i < COLS; ++i) {
        scr_col = i;
        if (i >= 68) {      /* the menu's key at the right */
            scr_putc(" HELP: menu "[i - 68]);
        } else {
            scr_putc(*s ? *s++ : ' ');
        }
    }
}

static void redraw(void)
{
    for (sh_row = 0; sh_row < ROWS; ++sh_row) {
        sh_from = 0;
        sh_to = COLS;
        sh_draw();
    }
    status();
    cursor_shown = 0;
    cursor(1);
}

static void clear_slot(unsigned char r)
{
    memset(chr_at(r), ' ', COLS);
    memset(atr_at(r), 0, COLS);
}

/* rows top..bot one up, bot blank */
void scroll_up(unsigned char top, unsigned char bot)
{
    unsigned char s = srow[top], r;
    for (r = top; r < bot; ++r)
        srow[r] = srow[r + 1];
    srow[bot] = s;
    clear_slot(bot);
    scr_top = top;
    scr_bot = bot;
    scr_scroll();
}

static void clear_all(void)
{
    unsigned char r;
    for (r = 0; r < ROWS; ++r) {
        srow[r] = r;
        clear_slot(r);
        scr_clrrow(r);
    }
    cur_r = cur_c = wrap_next = 0;
    cursor_shown = 0;
}

/* the connection */

static void hangup(void)
{
    n_close();
    online = 0;
    status();
}

/* the records (term.h): rec in the overlay area, from this program's file; 0 if it couldn't be read */
static char progname[17];
static unsigned char loaded;

static unsigned char load(unsigned char rec)
{
    unsigned char err;

    if (loaded == rec)
        return 1;
    loaded = 0;
    err = OpenRecordFile(progname);
    if (!err)
        err = PointRecord(rec);
    if (!err)
        err = ReadRecord(OVERLAY_ADDR, (unsigned)OVERLAY_SIZE);
    CloseRecordFile();
    if (err) {
        sprintf(line, "Disk error %d reading", err);
        ui_message(line, progname);
        return 0;
    }
    loaded = rec;
    return 1;
}

/* (with GEOS's screen) */
static void connect(void)
{
    unsigned char ok;

    ok = load(1) && conn_ask();
    if (ok) {
        if (online)
            hangup();
        if (n_open(url, N_READWRITE) != FN_OK) {
            ui_error("Couldn't connect.");
            ok = 0;
        }
    }
    memset(url, 0, URL_SIZE);           /* a password in it */
    /* the terminal's record back in: without it no connection */
    if (ok && load(2)) {
        term_reset();
        online = 1;
    } else if (ok) {
        n_close();
    }
}

/* CP/M's prompt on the cursor's line ("A0>", "B>"...): how many characters were typed after it, 0xff if it isn't
   there */
static unsigned char cpm_typed(void)
{
    const unsigned char *p = chr_at(cur_r);
    unsigned char i = 1;

    if (p[0] < 'A' || p[0] > 'P')
        return 0xff;
    while (i < 3 && p[i] >= '0' && p[i] <= '9')
        ++i;
    if (p[i] != '>' || cur_c <= i)
        return 0xff;
    return cur_c - i - 1;
}

/* CP/M at its prompt is told EXIT first (what was typed after the prompt rubbed out): FujiNet before
   fujinet-firmware's fix/cpm-close-hang hangs closing a CP/M session that's still running; then what it says before
   it ends is shown */
static void disconnect(void)
{
    unsigned waiting, tries;
    unsigned char connected, err, n;

    if (!online)
        return;
    n = kind == K_CPM ? cpm_typed() : 0xff;
    if (n != 0xff) {
        memset(RXBUF, 8, n);
        memcpy(RXBUF + n, "EXIT\r", 5);
        n_write(RXBUF, n + 5);
        for (tries = 0; tries < 200; ++tries) {
            if (n_status(&waiting, &connected, &err) != FN_OK || !connected)
                break;
            n = waiting > RXMAX ? RXMAX : waiting;
            if (waiting && n_read(RXBUF, n) == FN_OK)
                term_bytes(RXBUF, n);
        }
    }
    hangup();
}

/* appMain: what arrived, and the cursor's blinking */
/* Keys typed, sent together at the next poll: one SIO write for several keys. And FujiNet isn't asked about what
   arrived on every pass of the main loop: during an SIO transfer the keyboard isn't scanned (SioIdle switches it on
   again), so a key pressed and let go within one would be lost. While data comes it's read at once again; while the
   line is quiet only every POLL_FRAMES frames; a key goes at once, its echo comes with the next of those. */
#define TXMAX 32
#define POLL_FRAMES 3
static unsigned char txbuf[TXMAX], txlen, streaming;
static unsigned poll_at;

/* (full: dropped, as a full keyboard buffer would) */
void tx(const unsigned char *p, unsigned char n)
{
    if (txlen + n <= TXMAX) {
        memcpy(txbuf + txlen, p, n);
        txlen += n;
    }
}

static void poll(void)
{
    unsigned waiting;
    unsigned char connected, err, n, i;

    if (bell_at && scr_frames - bell_at > 4) {
        AUDC1 = 0;
        bell_at = 0;
    }
    if (suspended)
        return;
    if (online) {
        keypad();                       /* a CX-85 */
        if (txlen) {
            n = txlen;
            txlen = 0;
            if (n_write(txbuf, n) != FN_OK) {
                cursor(0);
                hangup();
                cursor(1);
                return;
            }
        }
        if (!streaming && scr_frames - poll_at < POLL_FRAMES)
            goto blink;
        poll_at = scr_frames;
        streaming = 0;
        if (n_status(&waiting, &connected, &err) != FN_OK) {
            hangup();
            return;
        }
        if (waiting) {
            n = waiting > RXMAX ? RXMAX : waiting;
            if (n_read(RXBUF, n) != FN_OK) {
                hangup();
                return;
            }
            streaming = 1;
            cursor(0);
            i = 0;
            if (skipping) {             /* OPTION+C: thrown away, up to the host's echo of the ^C ("^C") */
                skip_at = scr_frames;
                for (; i < n; ++i) {
                    if (RXBUF[i] == 'C' && skip_caret)
                        break;
                    skip_caret = RXBUF[i] == '^';
                }
                if (i == n) {
                    cursor(1);
                    return;
                }
                skipping = 0;
                term_skipped();
                if (i)                  /* shown from the ^ (in the last read: put back) */
                    --i;
                else
                    term_bytes((const unsigned char *)"^", 1);
            }
            term_bytes(RXBUF + i, n - i);
            cursor(1);
            blink_at = scr_frames;
            return;
        }
        if (skipping && scr_frames - skip_at > 25) {   /* quiet for half a second: what comes now is shown */
            skipping = 0;
            term_skipped();
        }
        if (!connected || (err > 1 && err != N_EOF)) {
            cursor(0);
            hangup();
            cursor(1);
            return;
        }
    }
blink:
    if (scr_frames - blink_at >= 20) {
        blink_at = scr_frames;
        cursor(!cursor_shown);
    }
}

/* keys */

static void colors(void)
{
    scr_color(hue << 4 | bglum, fglum);
}

/* the colour keys (OPTION+key: key | $80); 1 when it was one */
static unsigned char colorkey(unsigned char k)
{
    switch (k) {
    case 'b' | 0x80: hue = (hue + 1) & 15; break;
    case 'B' | 0x80: hue = (hue - 1) & 15; break;
    case 'l' | 0x80: bglum = (bglum + 2) & 15; break;
    case 'L' | 0x80: bglum = (bglum - 2) & 15; break;
    case 'f' | 0x80: fglum = (fglum + 2) & 15; break;
    case 'F' | 0x80: fglum = (fglum - 2) & 15; break;
    case 'r' | 0x80: hue = 9; bglum = 10; fglum = 4; break;
    default: return 0;
    }
    colors();
    return 1;
}

static void open_menu(void);

static void key(void)
{
    unsigned char k = keyData;

    if (suspended) {                    /* the menu is up: ESC or HELP again closes it */
        if (k == KEY_LARROW || k == KEY_BPS || k == ('m' | 0x80))
            resume();
        return;
    }
    if (k == KEY_BPS || k == ('m' | 0x80)) {
        open_menu();
        return;
    }
    if (colorkey(k))
        return;
    if (!online) {
        if (k == CR) {
            suspend();
            connect();
            resume();
        }
        return;
    }
    key_send(k);
}

/* menus and dialog boxes: GEOS's screen while they're up */

static void suspend(void)
{
    if (suspended)
        return;
    cursor(0);
    suspended = 1;
    scr_close();
    UseSystemFont();
}

static void resume(void)
{
    mouseOn &= ~SET_MENUON;             /* the menu bar off */
    MouseOff();                         /* and the pointer, as when the program starts: a dialog box left it on */
    scr_open();
    suspended = 0;
    redraw();
}

static void menuInfo(void);
static void menuConnect(void);
/* the other emulation, now (record 2 is in while connected; offline it's what the next connection starts with) */
static void menuEmul(void)
{
    GotoFirstMenu();
    emul ^= 1;
    if (online)
        term_reset();
    resume();
}

static void menuDisconnect(void);
static void menuQuit(void);
static void menuEmul(void);

static struct menu geosMenu = {
    { 0, 0, 0, 0 }, 1 | VERTICAL,
    { { "FujiNet Terminal info", MENU_ACTION, menuInfo } }
};

static struct menu fileMenu = {
    { 0, 0, 0, 0 }, 3 | VERTICAL,
    {
        { "connect...", MENU_ACTION, menuConnect },
        { "disconnect", MENU_ACTION, menuDisconnect },
        { "quit", MENU_ACTION, menuQuit },
    }
};

static void menuDelete(void);

/* the emulation, DELETE: the items name what choosing them gives */
static struct menu termMenu = {
    { 0, 0, 0, 0 }, 2 | VERTICAL,
    {
        { "", MENU_ACTION, menuEmul },
        { "", MENU_ACTION, menuDelete },
    }
};

static struct menu mainMenu = {
    { 0, UI_MENU_H - 1, 0, 0 }, 3 | HORIZONTAL,
    {
        { "geos", SUB_MENU, &geosMenu },
        { "file", SUB_MENU, &fileMenu },
        { "terminal", SUB_MENU, &termMenu },
    }
};

static void open_menu(void)
{
    termMenu.items[0].name = emul == E_VT100 ? "ADM-3A emulation" : "VT100 emulation";
    termMenu.items[1].name = del_bs ? "DELETE sends DEL" : "DELETE sends BS";
    suspend();
    ui_menu(&mainMenu);
}

static void menuInfo(void)
{
    GotoFirstMenu();
    ui_about("FujiNet Terminal " VERSION, "Font from Ice-T by Itay Chamiel");
    resume();
}

static void menuConnect(void)
{
    GotoFirstMenu();
    connect();
    resume();
}

static void menuDelete(void)
{
    GotoFirstMenu();
    del_bs ^= 1;
    resume();
}

static void menuDisconnect(void)
{
    GotoFirstMenu();
    resume();
    cursor(0);
    disconnect();
    cursor(1);
}

static void menuQuit(void)
{
    GotoFirstMenu();
    resume();
    cursor(0);
    disconnect();
    frames_off();
    scr_close();
    scr_color(0x9a, 0x94);
    EnterDeskTop();
}

/* a click: on the status line it opens the menu; anywhere while the menu is up (not on it) closes it */
static void click(void)
{
    if (mouseData & 0x80)
        return;
    if (suspended)
        resume();
    else if (mouseYPos >= STATUS_ROW * 8)
        open_menu();
}

void main(int argc, char *argv[])
{
    (void)argc;
    strncpy(progname, argv[0], sizeof(progname) - 1);
    if (!fn_present()) {
        fn_error = FN_NODRIVER;
        ui_error("FujiNet Terminal can't start.");
        EnterDeskTop();
    }
    colors();
    scr_clear();            /* (rows in screen order) */
    clear_all();
    scr_open();
    frames_on();
    redraw();
    appMain = poll;
    keyVector = key;
    otherPressVec = click;
    MainLoop();     /* GEOS runs the terminal from here on (returning from main would leave to DeskTop) */
}
