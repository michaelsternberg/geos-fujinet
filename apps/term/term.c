/*
 * FujiNet Terminal for GEOS: CP/M (FujiNet's RunCPM), telnet, SSH and TCP through FujiNet's N: device, on an 80x24
 * screen of 4x8 characters (screen.s). The design and what's done: docs/dev/terminal.md.
 *
 * The terminal runs in GEOS's main loop: appMain reads what arrived, keyVector sends keys. The screen is the
 * terminal's own (screen.s's display list) except while a menu or dialog box is up: suspend() gives GEOS its
 * screen back, resume() takes it again and redraws the 80x24 characters from the copy kept here (shadow).
 */

#include <geos.h>
#include <string.h>
#include <stdlib.h>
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
/* the options: the session's (opts.c reads the saved ones), and the defaults for new phone book entries */
opts_t opt = { OPTS_VERSION, 0, 0, 0, 0, 0, 0, 1, 0, 9, 10, 4 };
opts_t opt_def;
unsigned char pb_active, pb_action, pb_sel, sess_entry = 0xff, sess_opts;

static unsigned char online;
unsigned char kind, emul, skipping, bell_len, da_item;
unsigned char charset, font_cs, pb_dirty;
unsigned bell_at, skip_at;
unsigned char skip_caret;
char name[40];
char line[80];
/* the user's language (lang.c fills them) */
unsigned char lang_n, lang_key[LANG_MAX];
unsigned lang_cp[LANG_MAX];
char term_lang[3], lang_names[LANG_CHOICES][20];

static void suspend(void);
static void resume(void);

/* the screen copy */

unsigned char *chr_at(unsigned char r)
{
    return SH_CHR + srow[r] * COLS;
}

/* (40 columns: no attributes, the ROM font is where they'd be; a row of 0s instead, never anything else: one
   shared by all the rows, so nothing may write other than 0 into it) */
static unsigned char noattr[COLS];

unsigned char *atr_at(unsigned char r)
{
    return scr_wide ? noattr : SH_ATR + srow[r] * COLS;
}

void draw_cell(unsigned char r, unsigned char c, unsigned char inv)
{
    scr_row = r;
    scr_col = c;
    scr_attr = atr_at(r)[c] ^ inv;
    scr_putc(chr_at(r)[c]);
}

unsigned char cursor_off;              /* the terminal hid it (emu.c) */

void cursor(unsigned char on)
{
    if (cursor_off)
        on = 0;
    if (on == cursor_shown || suspended)
        return;
    cursor_shown = on;
    draw_cell(cur_r, cur_c, on ? (opt.cur_ul ? A_UNDERLINE : A_INVERSE) : 0);
}

/* s on the status line, the menu's key at its right (a longer s: all 80 columns, no room for the key: a transfer's,
   while the key does nothing) */
void status_text(const char *s)
{
    unsigned char i, help = strlen(s) < 68;

    scr_attr = A_INVERSE;
    scr_row = STATUS_ROW;
    for (i = 0; i < COLS; ++i) {
        scr_col = i;
        if (i >= 68 && help) {  /* the menu's key at the right */
            scr_putc(" HELP: menu "[i - 68]);
        } else {
            scr_putc(*s ? *s++ : ' ');
        }
    }
}

static void status(void)
{
    if (online)
        strcat(strcat(strcat(strcpy(line, " FujiNet Terminal   "), name), "   "),
               emul == E_VT100 ? (charset == CS_IBM ? "ANSI" : "VT100") : emul == E_ADM3A ? "ADM-3A" : "ATASCII");
    else
        strcpy(line, " FujiNet Terminal   offline: RETURN for the phone book");
    status_text(line);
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

/* a new line for the terminal's own text (the whole screen scrolls: a session's scrolling region is over) */
static void own_line(void)
{
    cur_c = wrap_next = 0;
    if (cur_r == ROWS - 1)
        scroll_up(0, ROWS - 1);
    else
        ++cur_r;
}

/* Trouble talking to FujiNet (an SIO command that failed after the driver's retries, or N:'s status with an error
   while it's still connected): a few polls in a row of it before the session is taken for over, so that a passing
   glitch doesn't end it. why: the last one's code, shown in the marker (0: the host closed the connection). */
#define TROUBLE_MAX 3
static unsigned char trouble, why;

/* SIO's PROCEED line: FujiNet pulses it while N: has something to read (data, the connection gone, an error). With
   a kernal that takes its interrupt (the SIO call's version 3: the address of the byte it sets, at $905c;
   geos-atari's kernal/irq/irq.s) the terminal asks N: for its status only when it's been set, and once a second
   anyway; it enables the interrupt (the PIA's CA1: PACTL bit 0) while connected. Without: every POLL_FRAMES. */
#define PACTL (*(volatile unsigned char *)0xd302)
#define PACTL_GEOS 0x3c                 /* (GEOS's: no interrupts, PORTA as I/O, the cassette motor off) */
#define NET_SET_INT_RATE 'Z'            /* (how often FujiNet pulses PROCEED: ms) */
#define INT_RATE 20
static unsigned char *proceed;          /* the kernal's PROCEED byte; 0: polled */

/* the interrupt on (and the byte set: N: asked at once) or off */
static void proceed_on(unsigned char on)
{
    if (!proceed)
        return;
    *proceed = 0xff;
    PACTL = PACTL_GEOS | on;
}

/* the session over: "--- disconnected from <name> ---" in inverse after the last of its output, "(error N)" in it
   when it wasn't the host that closed it (not while GEOS has the screen: a menu or dialog box, on the way to the
   phone book, which starts a new screen) */
static void hangup(void)
{
    static char num[4];
    unsigned char c;
    const char *p;

    n_close();
    online = 0;
    proceed_on(0);
    if (!suspended) {
        cursor(0);
        if (cur_c || wrap_next)
            own_line();
        strcat(strcpy(line, "--- disconnected from "), name);
        if (why)
            strcat(strcat(strcat(line, " (error "), utoa(why, num, 10)), ")");
        strcat(line, " ---");
        for (c = 0, p = line; *p && c < (scr_wide ? 40 : COLS); ++c, ++p) {
            if (scr_wide)                       /* (40 columns: ATASCII's inverse, no attributes) */
                chr_at(cur_r)[c] = *p | 0x80;
            else {
                chr_at(cur_r)[c] = *p;
                atr_at(cur_r)[c] = A_INVERSE;
            }
            draw_cell(cur_r, c, 0);
        }
        own_line();
    }
    status();
    cursor(1);
}

/* "Disk error <err> <what>", and the file's name */
static void disk_error(unsigned char err, const char *what, const char *file)
{
    strcat(strcat(strcpy(line, "Disk error "), utoa(err, line + 40, 10)), what);
    ui_message(line, file);
}

/* the records (term.h): rec in the overlay area, from this program's file; 0 if it couldn't be read */
static char progname[17];
static unsigned char loaded;

/* the terminal's record: 2 VT100, 4 ADM-3A (term.h) */
#define EMU_REC (emul == E_VT100 ? 2 : emul == E_ADM3A ? 4 : 7)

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
        disk_error(err, " reading", progname);
        return 0;
    }
    loaded = rec;
    return 1;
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
    why = 0;                            /* (ended here: no error in the marker) */
    resume();                           /* (on the terminal's screen: what CP/M says, the marker) */
    cursor(0);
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
   line is quiet only when PROCEED says there's something (and every SLOW_FRAMES), or without it every POLL_FRAMES
   frames; a key goes at once, its echo comes with the next of those. */
#define TXMAX 40                        /* (a password and its CR: auto-login) */
#define POLL_FRAMES 3
#define SLOW_FRAMES 50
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

/* telnet and TCP auto-login (a phone book entry's): its first prompt ("ogin:") answered with the user, then its
   second ("assword:") with the password (none: done after the user), each with a CR (ATASCII: its EOL, $9B);
   upper or lower case alike; given up after 20 seconds */
unsigned char login_state;
char login_user[24], login_pw[33], login_prompt[2][9];
static unsigned char login_i;
static unsigned login_at;

static void login_done(void)
{
    login_state = 0;
    memset(login_pw, 0, sizeof(login_pw));
}

static unsigned char lower(unsigned char c)
{
    return c >= 'A' && c <= 'Z' ? c | 0x20 : c;
}

static void login_scan(const unsigned char *p, unsigned char n)
{
    const char *s = login_prompt[login_state - 1], *a;
    unsigned char c;

    while (n--) {
        c = lower(*p++);
        if (c != lower(s[login_i])) {
            login_i = c == lower(s[0]);
            continue;
        }
        if (s[++login_i])
            continue;
        login_i = 0;
        a = login_state == 1 ? login_user : login_pw;
        tx((const unsigned char *)a, strlen(a));
        tx((const unsigned char *)(emul == E_ATASCII ? "\x9b" : "\r"), 1);
        if (login_state == 2 || !login_pw[0]) {
            login_done();
            return;
        }
        login_state = 2;
        s = login_prompt[1];
    }
}

static void do_action(void);

static void trouble_with(unsigned char code)
{
    why = code;
    if (++trouble >= TROUBLE_MAX)
        hangup();
}

static void poll(void)
{
    unsigned waiting;
    unsigned char connected, err, n, i;

    if (bell_at && scr_frames - bell_at > bell_len) {    /* the bell over (a tone or a flash) */
        AUDC1 = 0;
        bell_at = 0;
        colors();
    }
    if (pb_dirty) {                     /* the phone book changed: saved by record 5, then its own record again */
        pb_dirty = 0;
        if (load(5))
            pb_store();
        load(1);
        return;
    }
    if (pb_action) {                    /* the phone book asked for something */
        do_action();
        return;
    }
    if (suspended)
        return;
    if (login_state && scr_frames - login_at > 1000)
        login_done();
    if (online) {
        keypad();                       /* a CX-85 */
        if (txlen) {
            n = txlen;
            txlen = 0;
            if (n_write(txbuf, n) != FN_OK) {
                txlen = n;              /* (kept: sent at the next poll) */
                trouble_with(fn_error);
                return;
            }
        }
        if (!streaming && (proceed ? !*proceed && scr_frames - poll_at < SLOW_FRAMES
                                   : scr_frames - poll_at < POLL_FRAMES))
            goto blink;
        poll_at = scr_frames;
        streaming = 0;
        if (proceed)
            *proceed = 0;               /* (cleared before asking: what comes after sets it again) */
        if (n_status(&waiting, &connected, &err) != FN_OK) {
            trouble_with(fn_error);
            return;
        }
        if (waiting) {
            n = waiting > RXMAX ? RXMAX : waiting;
            if (n_read(RXBUF, n) != FN_OK) {
                trouble_with(fn_error);
                return;
            }
            trouble = 0;
            streaming = 1;
            if (login_state)
                login_scan(RXBUF, n);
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
        if (!connected) {               /* the host closed it */
            why = 0;
            hangup();
            return;
        }
        if (err > 1 && err != N_EOF) {
            trouble_with(err);
            return;
        }
        trouble = 0;
    }
blink:
    if (scr_frames - blink_at >= 20) {
        blink_at = scr_frames;
        cursor(!cursor_shown);
    }
}

/* keys */

/* Too close (less than 3 steps apart), the text and the background (and GEOS's menus and dialog boxes, in the same
   colours) can't be read: the text is moved 4 steps away then. The pointer (player 0, peach at start-up: lost on some
   backgrounds) is the background's colour XOR $88: half the brightness range away from it, and the hue across the
   colour wheel. The text prompt (player 1, GEOS's dark green: a dialog's text field, the XMODEM file's name) the
   same. */
#define COLPM0 (*(volatile unsigned char *)0xd012)
#define COLPM1 (*(volatile unsigned char *)0xd013)

static unsigned char too_close(unsigned char a, unsigned char b)
{
    return (unsigned char)(a - b + 5) < 11;
}

/* the screen's colours, and the pointer's to go with them */
void set_colors(unsigned char bg, unsigned char fg)
{
    scr_color(bg, fg);
    COLPM1 = COLPM0 = bg ^ 0x88;
}

void show_colors(const opts_t *o)
{
    set_colors(o->hue << 4 | o->bglum, o->fglum);
}

void colors(void)
{
    if (too_close(opt.fglum, opt.bglum))
        opt.fglum = (opt.bglum + 8) & 15;
    show_colors(&opt);
}

static void open_menu(void);

static void pb_enter(void);

static void key(void)
{
    unsigned char k = keyData;

    if (pb_active) {
        pb_key(k);
        return;
    }
    if (suspended) {                    /* the menu is up: ESC or HELP again closes it */
        if (k == KEY_LARROW || k == KEY_BPS || k == ('m' | 0x80))
            resume();
        return;
    }
    if (k == KEY_BPS || k == ('m' | 0x80)) {
        open_menu();
        return;
    }
    if (!online) {
        if (k == CR)
            pb_enter();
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
    if (!suspended)
        return;
    mouseOn &= ~SET_MENUON;             /* the menu bar off */
    MouseOff();                         /* and the pointer, as when the program starts: a dialog box left it on */
    scr_open();
    suspended = 0;
    redraw();
}

static void menuInfo(void);
static void menuPhone(void);
static void menuDisconnect(void);
static void menuQuit(void);
static void menuOptions(void);
static void menuSend(void);
static void menuKeys(void);
static void __fastcall__ menuXfer(unsigned char n);
static void __fastcall__ menuLang(unsigned char n);

/* its first item, then up to DA_MAX desk accessories (da_scan fills them in) */
struct menu geosMenu = {
    { 0, 0, 0, 0 }, 1 | VERTICAL,
    {
        { "FujiNet Terminal info", MENU_ACTION, menuInfo },
        { 0 }, { 0 }, { 0 }, { 0 }, { 0 }, { 0 }, { 0 }, { 0 }
    }
};

static struct menu fileMenu = {
    { 0, 0, 0, 0 }, 2 | VERTICAL,
    {
        { "phone book", MENU_ACTION, menuPhone },
        { "quit", MENU_ACTION, menuQuit },
    }
};

/* the language (in the phone book's file menu too): its items' names are lang.c's, the one chosen marked */
struct menu langMenu = {
    { 0, 0, 0, 0 }, LANG_CHOICES | VERTICAL,
    {
        { lang_names[0], MENU_ACTION, menuLang }, { lang_names[1], MENU_ACTION, menuLang },
        { lang_names[2], MENU_ACTION, menuLang }, { lang_names[3], MENU_ACTION, menuLang },
        { lang_names[4], MENU_ACTION, menuLang },
    }
};

static struct menu termMenu = {
    { 0, 0, 0, 0 }, 6 | VERTICAL,
    {
        { "options...", MENU_ACTION, menuOptions },
        { "language", SUB_MENU, &langMenu },
        { "receive file (XMODEM)...", MENU_ACTION, menuXfer },      /* (items 2 and 3: menuXfer) */
        { "send file (XMODEM)...", MENU_ACTION, menuXfer },
        { "send password", MENU_ACTION, menuSend },
        { "disconnect", MENU_ACTION, menuDisconnect },
    }
};

static struct menu helpMenu = {
    { 0, 0, 0, 0 }, 1 | VERTICAL,
    {
        { "keys...", MENU_ACTION, menuKeys },
    }
};

static struct menu mainMenu = {
    { 0, UI_MENU_H - 1, 0, 0 }, 4 | HORIZONTAL,
    {
        { "geos", SUB_MENU, &geosMenu },
        { "file", SUB_MENU, &fileMenu },
        { "terminal", SUB_MENU, &termMenu },
        { "help", SUB_MENU, &helpMenu },
    }
};

static void open_menu(void)
{
    suspend();
    ui_menu(&mainMenu);
}

/* after a menu item or dialog box: the phone book's screen again, or the terminal's */
void back(void)
{
    if (!pb_active)
        resume();
    else if (load(1))
        pb_redraw();
}

static void menuInfo(void)
{
    GotoFirstMenu();
    ui_about("FujiNet Terminal " VERSION, "Font from Ice-T by Itay Chamiel");
    back();
}

/* the options dialog (record 3) on the session's options: OK keeps them for its phone book entry (put there when
   the phone book is read next), or, with no entry, saves them as Terminal Prefs, the defaults for new entries; then
   the terminal's record back (another emulation resets it) */
static void menuOptions(void)
{
    unsigned char e = emul, cs = charset, entry = online && sess_entry != 0xff;
    GotoFirstMenu();
    if (entry)
        strcat(strcpy(line, "Options for "), name);
    else
        strcpy(line, "Terminal options");
    if (load(3) && opts_dialog(&opt, &emul, &charset, line)) {
        if (entry) {
            sess_opts = 1;
        } else {
            opt_def = opt;
            if (!load(5) || opts_save())
                ui_message("Couldn't save the options", "on the disk.");
        }
    }
    if (online && (e != emul || cs != charset)) {   /* another emulation or character set: 40 columns or 80, the
                                                       font's upper half, a clear screen */
        scr_wide = emul == E_ATASCII ? 0x80 : 0;
        if (load(5))
            font_load();
        clear_all();
    }
    if (online && load(EMU_REC))
        term_opts(e != emul);
    back();
}

/* the phone book's screen (asked first when connected: the connection ends) */
static void pb_enter(void)
{
    if (online) {
        if (DlgBoxYesNo("Disconnect for", "the phone book?") != YES) {
            back();
            return;
        }
        disconnect();
    }
    show_colors(&opt_def);              /* the default colours before it's drawn */
    suspend();
    if (!load(1)) {
        colors();
        resume();
        return;
    }
    pb_active = 1;
    pb_show();                          /* (a session's changed options put in its entry first: opt kept till then) */
    opt = opt_def;                      /* a session's gone */
    colors();
}

/* the connection's saved password typed (record 3 opens it; then the terminal's record again) */
static void menuSend(void)
{
    GotoFirstMenu();
    if (online && load(3)) {
        pb_send();
        load(EMU_REC);
    }
    back();
}

/* language -> item n (GEOS gives its number in A): done from the main loop (do_action), once GEOS has closed its
   menus (redrawn in here, the screen got a submenu's edge back over it) */
static unsigned char lang_pick;

static void __fastcall__ menuLang(unsigned char n)
{
    GotoFirstMenu();
    lang_pick = n;
    pb_action = PA_LANG;
}

/* receive file, send file (items 2, 3): done from the main loop (do_action, PA_RECV, PA_SEND), the menus closed */
static void __fastcall__ menuXfer(unsigned char n)
{
    GotoFirstMenu();
    if (online)
        pb_action = PA_RECV - 2 + n;
    else
        back();
}

/* the keys (record 5's dialog; then the terminal's record again) */
static void menuKeys(void)
{
    GotoFirstMenu();
    if (load(5))
        keys_help();
    if (online)
        load(EMU_REC);
    back();
}

static void menuPhone(void)
{
    GotoFirstMenu();
    pb_enter();
}

static void quit(void)
{
    disconnect();
    if (sess_opts && load(1))           /* (the session's options into its entry: the phone book read, saved) */
        pb_load();
    frames_off();
    proceed_on(0);
    if (!suspended)
        scr_close();
    scr_color(0x9a, 0x94);
    COLPM0 = 0x3c;                      /* (GEOS's pointer and text prompt colours) */
    COLPM1 = 0xc4;
    EnterDeskTop();
}

/* what the phone book asked for (record 1's code can't load another record itself): connect to entry pb_sel or to
   what's typed, entry pb_sel's options, quit. Connected, the terminal's screen starts again (the phone book was
   in its copy's memory). */
static void do_action(void)
{
    unsigned char a = pb_action, ok;
    pb_entry_t *e = PB_ENTRY(pb_sel);
    const char *note;

    pb_action = PA_NONE;
    if (a == PA_QUIT)
        quit();
    if (a == PA_NEW || a == PA_EDIT) {  /* the entry dialog (record 3), then the phone book saved, its list again */
        if (load(3) && pb_edit(a == PA_NEW) && load(1))
            pb_saved();
        if (load(1))
            pb_redraw();
        return;
    }
    if (a == PA_MASTER || a == PA_FORGET) {    /* record 3's (crypt.c), then the phone book saved, or read again */
        ok = load(3) && (a == PA_MASTER ? pb_master() : pb_forget());
        if (load(1)) {
            if (pb_reload)
                pb_load();
            else if (ok)
                pb_saved();
            pb_reload = 0;
        }
        return;
    }
    if (a == PA_RECV || a == PA_SEND) { /* XMODEM (records 8 and 6, in place of the terminal's): the file and drive
                                           asked, the file received or sent, what came of it said; then the
                                           terminal's record again */
        if (load(8) && xm_ask(a == PA_SEND) && load(6)) {
            resume();
            note = xm_go();             /* (its second line) */
            suspend();                  /* (what came of it is in line: the status line is drawn again later) */
            ui_message(line, note);
        }
        if (proceed)
            *proceed = 0xff;            /* (N: asked at once) */
        load(EMU_REC);
        back();
        return;
    }
    if (a == PA_LANG) {                 /* kept in Terminal Prefs, its letters loaded (record 5); the screen again */
        if (load(5))
            lang_set(lang_pick);
        if (online)
            load(EMU_REC);
        back();
        return;
    }
    if (a == PA_KEYS) {
        if (load(5))
            keys_help();
        load(1);
        return;
    }
    if (a == PA_OPTIONS) {
        if (load(3) && opts_dialog(&e->opts, &e->emul, &e->charset, e->name) && load(1))
            pb_saved();
        load(1);
        return;
    }
    login_state = 0;
    sess_entry = a == PA_QUICK ? 0xff : pb_sel;
    sess_opts = 0;
    if (a == PA_QUICK)
        opt = opt_def;
    if (a == PA_CONNECT && e->pwmode == PW_SAVED && !(load(3) && pb_open(e, sess_plain))) {
        load(1);                        /* (a saved password: record 3 opens it for pb_prepare) */
        return;
    }
    ok = load(1) && (a == PA_QUICK ? conn_ask() : pb_prepare());
    if (ok && n_open(url, N_READWRITE) != FN_OK) {
        ui_error("Couldn't connect.");
        ok = 0;
    }
    memset(url, 0, URL_SIZE);           /* a password in it */
    if (ok && (emul == E_VT100 ? charset : CS_UTF8) != font_cs && load(5))
        font_load();                    /* the font's upper half for the character set (record 5) */
    if (ok && !load(EMU_REC)) {               /* the terminal's record: without it no connection */
        n_close();
        ok = 0;
    }
    if (!ok) {
        login_done();
        load(1);
        return;
    }
    pb_active = 0;
    online = 1;
    trouble = why = 0;
    if (proceed) {                      /* PROCEED: often enough for typing, then its interrupt */
        fn_cmd(FN_DEV_NET, NET_SET_INT_RATE, FN_NONE, 0, 0, INT_RATE, 0, 5);
        proceed_on(1);
    }
    login_at = scr_frames;
    scr_wide = emul == E_ATASCII ? 0x80 : 0;
    term_reset();                       /* (ATASCII: the ROM font copied too) */
    clear_all();
    colors();
    resume();
}

/* a desk accessory (da_pick: da_item its menu item): GEOS keeps the program's memory and vectors meanwhile. The
   frame counter stops first: it's in the memory GEOS saves to its swap file and reads back to check, and a counter
   changing in between made that check fail (WR_VER_ERR) */
void da_run(void)
{
    unsigned char err;
    GotoFirstMenu();
    frames_off();
    proceed_on(0);                      /* (the desk accessory runs GEOS's way) */
    err = GetFile(0, DA_NAMES + (da_item - 1) * 17, 0, 0, 0);
    proceed_on(online);
    frames_on();
    if (err)
        disk_error(err, "", DA_NAMES + (da_item - 1) * 17);
    back();
}

static void menuDisconnect(void)
{
    GotoFirstMenu();
    resume();                           /* (not connected: the menu closed all the same) */
    disconnect();
}

static void menuQuit(void)
{
    GotoFirstMenu();
    quit();
}

/* a click: on the status line it opens the menu; anywhere while the menu is up (not on it) closes it */
static void click(void)
{
    if (pb_active) {
        pb_click();
        return;
    }
    if (mouseData & 0x80)
        return;
    if (suspended)
        resume();
    else if (mouseYPos >= STATUS_ROW * 8)
        open_menu();
}

/* term.cfg's FARBSS: zeroed here, as cc65's start-up zeroes BSS */
extern char _FARBSS_RUN__[], _FARBSS_SIZE__[];

void main(int argc, char *argv[])
{
    memset(_FARBSS_RUN__, 0, (unsigned)_FARBSS_SIZE__);
    (void)argc;
    strncpy(progname, argv[0], sizeof(progname) - 1);
    if (fn_present() && *(unsigned char *)0x9052 >= 3)  /* the SIO call's version: 3, PROCEED's byte */
        proceed = *(unsigned char **)0x905c;
    if (!fn_present()) {
        fn_error = FN_NODRIVER;
        ui_error("FujiNet Terminal can't start.");
        EnterDeskTop();
    }
    if (load(3))            /* the desk accessories */
        da_scan();
    if (load(5)) {          /* the saved options and language; the language's letters */
        opts_load();
        lang_load();
    }
    opt_def = opt;
    colors();
    scr_clear();            /* (rows in screen order) */
    clear_all();
    scr_open();
    frames_on();
    redraw();
    appMain = poll;
    keyVector = key;
    otherPressVec = click;
    pb_enter();             /* the phone book first */
    MainLoop();     /* GEOS runs the terminal from here on (returning from main would leave to DeskTop) */
}
