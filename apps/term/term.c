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

#define KBCODE (*(volatile unsigned char *)0xd209)

unsigned char srow[ROWS];
unsigned char cur_r, cur_c, cur_attr, wrap_next;
static unsigned char cursor_shown, suspended;
static unsigned blink_at;
static unsigned char hue = 9, bglum = 10, fglum = 4;

static unsigned char online;
unsigned char kind;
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

/* a glyph of the font for a character (screen.s's glyphs are ASCII; control codes there are line drawing) */
static unsigned char glyph(unsigned char c)
{
    return c >= 32 && c < 127 ? c : ' ';
}

void draw_cell(unsigned char r, unsigned char c, unsigned char inv)
{
    scr_row = r;
    scr_col = c;
    scr_attr = atr_at(r)[c] ^ inv;
    scr_putc(glyph(chr_at(r)[c]));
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
        sprintf(line, " FujiNet Terminal   %s   ADM-3A", name);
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
    unsigned char r, c;
    for (r = 0; r < ROWS; ++r)
        for (c = 0; c < COLS; ++c)
            draw_cell(r, c, 0);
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
            if (waiting && n_read(RXBUF, waiting > RXMAX ? RXMAX : waiting) == FN_OK) {
                unsigned char i, n = waiting > RXMAX ? RXMAX : waiting;
                for (i = 0; i < n; ++i)
                    term_byte(RXBUF[i]);
            }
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

static void poll(void)
{
    unsigned waiting;
    unsigned char connected, err, n, i;

    if (suspended)
        return;
    if (online) {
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
            cursor(0);
            for (i = 0; i < n; ++i)
                term_byte(RXBUF[i]);
            cursor(1);
            blink_at = scr_frames;
            streaming = 1;
            return;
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

/* the Atari key code (POKEY KBCODE, bits 0-5) of a..z */
static const unsigned char letter_kbcode[26] = {
    0x3f, 0x15, 0x12, 0x3a, 0x2a, 0x38, 0x3d, 0x39, 0x0d, 0x01, 0x05, 0x00, 0x25,
    0x23, 0x08, 0x0a, 0x2f, 0x28, 0x3e, 0x2d, 0x0b, 0x10, 0x2e, 0x16, 0x2b, 0x17
};
#define KB_9 0x30
#define KB_0 0x32

static unsigned char out[4];

/* the bytes a key sends (into out), how many */
static unsigned char keymap(unsigned char k)
{
    unsigned char kb = KBCODE, n = 1;

    /* CTRL: GEOS gives CTRL+letter as the letter, CTRL+9 and CTRL+0 as the digits; KBCODE has the key pressed last,
       bit 7 CTRL (only when it's this key's code: a key put in GEOS's queue otherwise isn't taken for CTRL) */
    if (kb & 0x80) {
        if (k >= 'a' && k <= 'z' && (kb & 0x3f) == letter_kbcode[k - 'a']) {
            out[0] = k - 'a' + 1;
            return 1;
        }
        if (k == '9' && (kb & 0x3f) == KB_9) {
            out[0] = '{';
            return 1;
        }
        if (k == '0' && (kb & 0x3f) == KB_0) {
            out[0] = '}';
            return 1;
        }
    }
    switch (k) {
    case CR: out[0] = 13; break;
    case TAB: out[0] = 9; break;
    case KEY_LARROW: out[0] = 27; break;                /* ESC */
    /* DELETE: DEL, which WordStar, RunCPM and Linux take for "delete left" (an option later: BS); SHIFT+DELETE
       and the left arrow (CTRL+left arrow) BS, ^H (ADM-3A's left) */
    case KEY_DELETE: out[0] = 127; break;
    case 8: out[0] = 8; break;
    case KEY_UP: out[0] = 11; break;                    /* the arrows: ^K ^J ^L (ADM-3A) */
    case KEY_DOWN: out[0] = 10; break;
    case KEY_RIGHT: out[0] = 12; break;
    case KEY_F7: out[0] = '`'; break;                   /* CTRL+7, as Ice-T */
    case '[' | 0x80: out[0] = '{'; break;               /* OPTION+[ ] ' ^: the characters the keyboard lacks */
    case ']' | 0x80: out[0] = '}'; break;
    case '\'' | 0x80: out[0] = '`'; break;
    case '^' | 0x80: out[0] = '~'; break;
    default:
        if (k < 32 || k > 126)
            return 0;
        out[0] = k;
    }
    return n;
}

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
    unsigned char k = keyData, n;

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
    n = keymap(k);
    if (txlen + n <= TXMAX) {           /* (full: the key is dropped, as a full keyboard buffer would) */
        memcpy(txbuf + txlen, out, n);
        txlen += n;
    }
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
static void menuDisconnect(void);
static void menuQuit(void);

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

static struct menu mainMenu = {
    { 0, UI_MENU_H - 1, 0, 0 }, 2 | HORIZONTAL,
    {
        { "geos", SUB_MENU, &geosMenu },
        { "file", SUB_MENU, &fileMenu },
    }
};

static void open_menu(void)
{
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
