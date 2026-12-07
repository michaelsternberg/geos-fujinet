/*
 * FujiNet Clock for GEOS: what FujiNet's clock answers, byte by byte, and whether GEOS's start-up would take it
 *
 * A diagnostic. geos-atari's kernal sets GEOS's date and time at start-up from FujiNet's clock (FujiNetTime in
 * kernal/start/start_atari.s): SIO device $45, command $93 (APETIME), 6 bytes (day, month, year, hour, minute,
 * second), aux1 0. It keeps GEOS's date as it is when the status isn't 1 (OK), or when a byte isn't below its
 * limit (32, 13, 100, 24, 60, 60), or the day or month is 0. This program sends the same command, the same way
 * (the disk driver's SIO entry, at the disk's speed), and shows the status, the bytes received, each value and
 * its check, what GEOS would do with it, and GEOS's clock as it is. "repeat" reads every 2 seconds, with a count
 * of each outcome and the last reads: a clock that isn't set yet (FujiNet without the time from the network) or
 * an answer that comes only now and then shows there.
 */

#include <geos.h>
#include <string.h>
#include <stdio.h>
#include "fujinet.h"
#include "ui.h"

#define VERSION "1.0"

#define DEV_CLOCK   0x45
#define CMD_TIME    0x93        /* APETIME: in FujiNet's time zone (its web page) */
#define CMD_TZTIME  0x9a        /* APETIME: in the time zone set with $99 (UTC when none was) */
#define SIO_VERSION (*(unsigned char *)0x9052)

#define HISTORY 4

/* GEOS's start-up checks, as FujiNetTime has them */
static const unsigned char limit[6] = { 32, 13, 100, 24, 60, 60 };
static const char *const field[6] = { "day", "month", "year", "hour", "min", "sec" };

static struct window win = { 20, 192, 8, 311 };

static unsigned char cmd = CMD_TIME;
static unsigned char t[6];          /* the answer, cleared first as the kernal's is at start-up (zeros) */
static unsigned char st;            /* the status */
static unsigned got;                /* bytes received */
static unsigned char bad;           /* a bit per value out of range (bit 0 the day), 0x80 no answer */
static unsigned char repeat;
static unsigned char lastSec, ticks;

static unsigned reads, nOk, nRange, nTimeout, nNak, nErr;

typedef struct {
    unsigned n;
    unsigned char cmd, st, got, bad;
    unsigned char t[6];
} entry;
static entry hist[HISTORY];
static unsigned char nHist;

static char line[96];
static char text[900];              /* the report, for the Text Scrap */

static void menuInfo(void);
static void menuRead(void);
static void menuRepeat(void);
static void menuSet(void);
static void menuCopy(void);
static void menuQuit(void);
static void menuCmd93(void);
static void menuCmd9A(void);

static struct menu geosMenu = {
    { 0, 0, 0, 0 }, 1 | VERTICAL,
    { { "FujiNet Clock info", MENU_ACTION, menuInfo } }
};

static char repeatItem[] = "  repeat every 2 s";
static struct menu fileMenu = {
    { 0, 0, 0, 0 }, 5 | VERTICAL,
    {
        { "read again", MENU_ACTION, menuRead },
        { repeatItem, MENU_ACTION, menuRepeat },
        { "set GEOS's clock", MENU_ACTION, menuSet },
        { "copy to Text Scrap", MENU_ACTION, menuCopy },
        { "quit", MENU_ACTION, menuQuit },
    }
};

static char cmd93Item[] = "* $93: FujiNet's time zone (start-up's)";
static char cmd9AItem[] = "  $9A: time zone set by $99 (or UTC)";
static struct menu cmdMenu = {
    { 0, 0, 0, 0 }, 2 | VERTICAL,
    {
        { cmd93Item, MENU_ACTION, menuCmd93 },
        { cmd9AItem, MENU_ACTION, menuCmd9A },
    }
};

static struct menu mainMenu = {
    { 0, UI_MENU_H - 1, 0, 0 }, 3 | HORIZONTAL,
    {
        { "geos", SUB_MENU, &geosMenu },
        { "file", SUB_MENU, &fileMenu },
        { "command", SUB_MENU, &cmdMenu },
    }
};

static const char *stName(unsigned char s)
{
    switch (s) {
    case FN_OK:       return "OK";
    case FN_TIMEOUT:  return "timeout: no answer";
    case FN_NAK:      return "NAK: the device refused it";
    case FN_DEVERR:   return "device error, or a bad data frame (checksum)";
    }
    return "?";
}

/* the start-up's checks: 0 GEOS takes it, else a bit per value out of range, 0x80 when there was no answer */
static unsigned char check(unsigned char s, const unsigned char *v)
{
    unsigned char i, b = 0;

    if (s != FN_OK)
        return 0x80;
    for (i = 0; i < 6; ++i)
        if (v[i] >= limit[i])
            b |= 1 << i;
    if (!v[0])
        b |= 1;
    if (!v[1])
        b |= 2;
    return b;
}

static void readClock(void)
{
    unsigned char i;
    entry *e;

    memset(t, 0, sizeof(t));
    st = fn_cmd(DEV_CLOCK, cmd, FN_READ, t, 6, 0, 0, 5);
    got = fn_got;
    bad = check(st, t);
    ++reads;
    if (!bad)
        ++nOk;
    else if (bad != 0x80)
        ++nRange;
    else if (st == FN_TIMEOUT)
        ++nTimeout;
    else if (st == FN_NAK)
        ++nNak;
    else
        ++nErr;
    /* the newest first */
    if (nHist < HISTORY)
        ++nHist;
    for (i = nHist - 1; i; --i)
        hist[i] = hist[i - 1];
    e = &hist[0];
    e->n = reads;
    e->cmd = cmd;
    e->st = st;
    e->got = got;
    e->bad = bad;
    memcpy(e->t, t, 6);
}

static void add(const char *s)
{
    unsigned l = strlen(text);

    if (l + strlen(s) + 2 < sizeof(text)) {
        strcpy(text + l, s);
        strcat(text + l, "\r");
    }
}

static const char *dateText(char *out, const unsigned char *v)
{
    sprintf(out, "%02u-%02u-%02u %02u:%02u:%02u", v[2], v[1], v[0], v[3], v[4], v[5]);
    return out;
}

static const char *verdict(char *out)
{
    static char d[24];
    unsigned char i;

    if (bad == 0x80) {
        strcpy(out, "GEOS would keep its date: no answer");
        return out;
    }
    if (!bad) {
        sprintf(out, "GEOS would take it: %s (yy-mm-dd)", dateText(d, t));
        return out;
    }
    strcpy(out, "GEOS would keep its date, out of range:");
    for (i = 0; i < 6; ++i)
        if (bad & (1 << i)) {
            strcat(out, " ");
            strcat(out, field[i]);
        }
    return out;
}

static void histText(char *out, const entry *e)
{
    sprintf(out, "#%u $%02X st %u, %u bytes: %02X %02X %02X %02X %02X %02X %s", e->n, e->cmd, e->st, e->got,
            e->t[0], e->t[1], e->t[2], e->t[3], e->t[4], e->t[5],
            e->bad == 0x80 ? "no answer" : e->bad ? "out of range" : "ok");
}

static void geosClock(unsigned char *v)
{
    v[0] = system_date.s_day;
    v[1] = system_date.s_month;
    v[2] = system_date.s_year;
    v[3] = system_date.s_hour;
    v[4] = system_date.s_minutes;
    v[5] = system_date.s_seconds;
}

#define COL0 76
#define COLW 38
#define STEP 12

/* a line's band erased before it's drawn again (not the whole window: a read every 2 s doesn't blink) */
static void band(unsigned char y)
{
    SetPattern(0);
    ui_rect(y - 9, y + 2, win.left + 1, win.right - 1);
    Rectangle();
}

static void row(unsigned char y, const char *label, const char *fmt, const unsigned char *v)
{
    unsigned char i;

    band(y);
    ui_text(label, y, 16);
    for (i = 0; i < 6; ++i) {
        sprintf(line, fmt, v[i]);
        ui_text(line, y, COL0 + i * COLW);
    }
}

/* the report: on the screen, and as text for the Text Scrap */
static void show(void)
{
    static char d[24];
    static unsigned char c[6];
    unsigned char y, i;

    text[0] = 0;
    y = win.top + 13 + 11;

    band(y);
    sprintf(line, "Device $45, command $%02X, aux1 0, 6 bytes; SIO call v%u", cmd, SIO_VERSION);
    ui_text(line, y, 16);
    add(line);
    y += STEP;
    band(y);
    sprintf(line, "Status %u (%s), %u of 6 bytes received", st, stName(st), got);
    ui_text_fit(line, y, 16, win.right - win.left - 24);
    add(line);
    y += STEP + 1;

    band(y);
    for (i = 0; i < 6; ++i)
        ui_text(field[i], y, COL0 + i * COLW);
    y += STEP;
    row(y, "hex", "$%02X", t);
    y += STEP;
    row(y, "decimal", "%u", t);
    y += STEP;
    row(y, "limit", "<%u", limit);
    y += STEP;
    band(y);
    ui_text("check", y, 16);
    for (i = 0; i < 6; ++i)
        ui_text(bad == 0x80 ? "-" : bad & (1 << i) ? "BAD" : "ok", y, COL0 + i * COLW);
    sprintf(line, "Bytes (day month year hour min sec): %02X %02X %02X %02X %02X %02X = %u %u %u %u %u %u",
            t[0], t[1], t[2], t[3], t[4], t[5], t[0], t[1], t[2], t[3], t[4], t[5]);
    add(line);
    y += STEP + 1;

    band(y);
    ui_text_fit(verdict(line), y, 16, win.right - win.left - 24);
    add(line);
    y += STEP;
    geosClock(c);
    band(y);
    sprintf(line, "GEOS's clock: %s", dateText(d, c));
    ui_text(line, y, 16);
    add(line);
    y += STEP;
    band(y);
    sprintf(line, "Reads %u: ok %u, out of range %u, timeout %u, NAK %u, error %u", reads, nOk, nRange, nTimeout,
            nNak, nErr);
    ui_text_fit(line, y, 16, win.right - win.left - 24);
    add(line);
    y += STEP;

    add("Last reads:");
    for (i = 0; i < nHist && i < 2; ++i) {
        histText(line, &hist[i]);
        band(y);
        ui_text_fit(line, y, 16, win.right - win.left - 24);
        y += STEP;
    }
    for (i = 0; i < nHist; ++i) {
        histText(line, &hist[i]);
        add(line);
    }
    ui_status(&win, repeat ? "Reading every 2 seconds (file: repeat)" : "RETURN or SPACE: read again");
}

static void readAndShow(void)
{
    readClock();
    show();
}

/* appMain: every 2 seconds of GEOS's clock while repeating */
static void tick(void)
{
    if (!repeat || system_date.s_seconds == lastSec || menuNumber)
        return;                     /* (not while a menu is open: the window would be drawn over it) */
    lastSec = system_date.s_seconds;
    if (++ticks >= 2) {
        ticks = 0;
        readAndShow();
    }
}

static void key(void)
{
    if (keyData == CR || keyData == ' ')
        readAndShow();
}

static void menuInfo(void)
{
    GotoFirstMenu();
    ui_about("FujiNet Clock " VERSION, "FujiNet's clock, as GEOS's start-up reads it");
}

static void menuRead(void)
{
    GotoFirstMenu();
    readAndShow();
}

static void menuRepeat(void)
{
    GotoFirstMenu();
    repeat = !repeat;
    repeatItem[0] = repeat ? '*' : ' ';
    ticks = 0;
    lastSec = system_date.s_seconds;
    show();
}

static void setCmd(unsigned char c)
{
    GotoFirstMenu();
    cmd = c;
    cmd93Item[0] = c == CMD_TIME ? '*' : ' ';
    cmd9AItem[0] = c == CMD_TZTIME ? '*' : ' ';
    readAndShow();
}

static void menuCmd93(void)
{
    setCmd(CMD_TIME);
}

static void menuCmd9A(void)
{
    setCmd(CMD_TZTIME);
}

/* as the kernal does at start-up, with the last answer, when it would take it */
static void menuSet(void)
{
    GotoFirstMenu();
    if (bad) {
        ui_message("The last answer isn't a date", "GEOS would take: GEOS's clock is kept.");
        return;
    }
    system_date.s_year = t[2];
    system_date.s_month = t[1];
    system_date.s_day = t[0];
    system_date.s_hour = t[3];
    system_date.s_minutes = t[4];
    system_date.s_seconds = t[5];
    show();
}

static void menuCopy(void)
{
    GotoFirstMenu();
    if (!text[0])
        return;
    if (ui_put_text_scrap(text, strlen(text)))
        ui_message("Can't write the Text Scrap.", "Is the disk full or write protected?");
    else
        ui_message("The report is in the Text Scrap:", "paste it into geoWrite.");
}

static void menuQuit(void)
{
    EnterDeskTop();
}

void main(void)
{
    ui_background();
    ui_menu(&mainMenu);
    if (!fn_present()) {
        fn_error = FN_NODRIVER;
        ui_error("FujiNet Clock reads FujiNet through");
        EnterDeskTop();
    }
    ui_window(&win, "FujiNet Clock");
    readAndShow();
    keyVector = key;
    appMain = tick;
    MainLoop();
}
