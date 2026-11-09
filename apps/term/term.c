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

#define VERSION "0.1"

#define COLS 80
#define ROWS 24
#define STATUS_ROW 24
#define KBCODE (*(volatile unsigned char *)0xd209)

/* FREE_RAM: the characters and attributes of the 24 rows (in slots: shadow row r is slot srow[r], turned round by
   scrolling as screen.s turns the screen's rows round), and what was read from N: */
#define SH_CHR ((unsigned char *)FREE_RAM)
#define SH_ATR (SH_CHR + COLS * ROWS)
#define RXBUF (SH_ATR + COLS * ROWS)
#define RXMAX 255
/* and screen.s's display list at $7000 */
#if COLS * ROWS * 2 + 256 > 0x1000
#error the screen copy runs into the display list
#endif

/* scr_attr's bits */
#define A_INVERSE 1
#define A_UNDERLINE 2

enum { K_NONE, K_CPM, K_TELNET, K_SSH, K_TCP, K_URL };

static unsigned char srow[ROWS];
static unsigned char cur_r, cur_c, cur_attr, wrap_next;
static unsigned char cursor_shown, suspended;
static unsigned blink_at;
static unsigned char hue = 9, bglum = 10, fglum = 4;

static unsigned char online, kind, last_rx;
static char conn[64];                   /* what was typed in the connect dialog */
/* the devicespec: in the receive buffer, which is free while connecting */
#define url ((char *)RXBUF)
#define URL_SIZE 256
static char name[40];                   /* for the status line */
static char line[64];
static char pw[UI_PASS_MAX + 1];

static void suspend(void);
static void resume(void);

/* the screen copy */

static unsigned char *chr_at(unsigned char r)
{
    return SH_CHR + srow[r] * COLS;
}

static unsigned char *atr_at(unsigned char r)
{
    return SH_ATR + srow[r] * COLS;
}

/* a glyph of the font for a character (screen.s's glyphs are ASCII; control codes there are line drawing) */
static unsigned char glyph(unsigned char c)
{
    return c >= 32 && c < 127 ? c : ' ';
}

static void draw_cell(unsigned char r, unsigned char c, unsigned char inv)
{
    scr_row = r;
    scr_col = c;
    scr_attr = atr_at(r)[c] ^ inv;
    scr_putc(glyph(chr_at(r)[c]));
}

static void cursor(unsigned char on)
{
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
        sprintf(line, " FujiNet Terminal   %s", name);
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
static void scroll_up(unsigned char top, unsigned char bot)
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

/* the terminal: what arrived, a byte at a time (a plain terminal so far: ADM-3A and VT100 come next) */

static void newline(void)
{
    if (cur_r == ROWS - 1)
        scroll_up(0, ROWS - 1);
    else
        ++cur_r;
}

static void put(unsigned char c)
{
    if (wrap_next) {
        wrap_next = 0;
        cur_c = 0;
        newline();
    }
    chr_at(cur_r)[cur_c] = c;
    atr_at(cur_r)[cur_c] = cur_attr;
    draw_cell(cur_r, cur_c, 0);
    if (cur_c == COLS - 1)
        wrap_next = 1;
    else
        ++cur_c;
}

static void term_byte(unsigned char c)
{
    switch (c) {
    case 13:
        cur_c = 0;
        wrap_next = 0;
        break;
    case 10:
    case 11:
    case 12:
        newline();
        break;
    case 8:
        if (cur_c)
            --cur_c;
        wrap_next = 0;
        break;
    case 9:
        cur_c = (cur_c | 7) + 1;
        if (cur_c > COLS - 1)
            cur_c = COLS - 1;
        break;
    default:
        if (c >= 32 && c < 127)
            put(c);
    }
}

/* the connection */

static void message(const char *l1, const char *l2)
{
    ui_message(l1, l2);
}

static void hangup(void)
{
    n_close();
    online = 0;
    status();
}

/* What was typed: "cpm", "telnet host[:port]", "ssh [user@]host[:port]", "tcp host:port", or a devicespec "N:..."
   as it is. 0 if it isn't one of these. */
static char work[64];

static unsigned char make_url(void)
{
    char *conn = work;
    char *arg = strchr(conn, ' ');
    char *at;

    if (arg) {
        *arg++ = 0;
        while (*arg == ' ')
            ++arg;
    }
    if (!strcmp(conn, "cpm") || !strcmp(conn, "CPM")) {
        kind = K_CPM;
        strcpy(url, "N:CPM://");
        strcpy(name, "CP/M");
    } else if ((conn[0] == 'N' || conn[0] == 'n') && conn[1] == ':') {
        kind = K_URL;
        strcpy(url, conn);
        if (arg) {
            strcat(url, " ");
            strcat(url, arg);
        }
        strncpy(name, conn, sizeof(name) - 1);
    } else if (!arg || !*arg) {
        return 0;
    } else if (!strcmp(conn, "telnet")) {
        kind = K_TELNET;
        sprintf(url, strchr(arg, ':') ? "N:TELNET://%s/" : "N:TELNET://%s:23/", arg);
        sprintf(name, "telnet %s", arg);
    } else if (!strcmp(conn, "tcp")) {
        kind = K_TCP;
        sprintf(url, "N:TCP://%s/", arg);
        sprintf(name, "tcp %s", arg);
    } else if (!strcmp(conn, "ssh")) {
        kind = K_SSH;
        at = strchr(arg, '@');
        if (!at)
            return 0;
        *at = 0;
        /* the password: none, the SD card's key (/.ssh/id_ed25519) */
        pw[0] = 0;
        sprintf(line, "Password for %s:", arg);
        if (!ui_ask_password(line, pw, UI_PASS_MAX))
            return 0xff;
        /* always with a port: FujiNet's URL parser loses the host of user@host without one ("Hostname required") */
        sprintf(url, pw[0] ? "N:SSH://%s:%s@%s%s/?term=vt100&cols=80&rows=24" : "N:SSH://%s%s@%s%s/?term=vt100&cols=80&rows=24",
                arg, pw, at + 1, strchr(at + 1, ':') ? "" : ":22");
        memset(pw, 0, sizeof(pw));
        sprintf(name, "ssh %s@%s", arg, at + 1);
    } else {
        return 0;
    }
    return 1;
}

static void connect(void)
{
    static char typed[64];
    unsigned char r;

    strcpy(typed, conn);
    if (DlgBoxGetString(typed, sizeof(typed) - 1, "Connect to: cpm, telnet host,",
                        "ssh user@host, tcp host:port") == CANCEL)
        return;
    strcpy(conn, typed);
    strcpy(work, typed);
    r = make_url();
    if (r == 0xff)
        return;
    if (!r) {
        message("Connect to what?", "e.g. ssh me@192.168.1.10");
        return;
    }
    if (online)
        hangup();
    if (n_open(url, N_READWRITE) != FN_OK) {
        memset(url, 0, URL_SIZE);
        ui_error("Couldn't connect.");
        return;
    }
    memset(url, 0, URL_SIZE);        /* a password in it */
    online = 1;
    last_rx = 0;
}

/* CP/M at its prompt is told EXIT first: today's FujiNet hangs closing a CP/M session that's still running
   (fujinet-firmware fix/cpm-close-hang fixes it); then what it says before it ends is shown */
static void disconnect(void)
{
    unsigned waiting, tries;
    unsigned char connected, err;

    if (!online)
        return;
    if (kind == K_CPM && last_rx == '>') {
        n_write("EXIT\r", 5);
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
            last_rx = RXBUF[n - 1];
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
#define KB_DELETE 0x34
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
    case KEY_DELETE: out[0] = 8; break;                 /* DELETE: BS (an option later: DEL) */
    case 8:                                             /* SHIFT+DELETE, or CTRL+left arrow */
        if ((kb & 0x3f) == KB_DELETE) {
            out[0] = 127;
            break;
        }
        /* the left arrow */
        out[0] = 27; out[1] = '['; out[2] = 'D'; n = 3;
        break;
    case KEY_UP: out[0] = 27; out[1] = '['; out[2] = 'A'; n = 3; break;
    case KEY_DOWN: out[0] = 27; out[1] = '['; out[2] = 'B'; n = 3; break;
    case KEY_RIGHT: out[0] = 27; out[1] = '['; out[2] = 'C'; n = 3; break;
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

void main(void)
{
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
