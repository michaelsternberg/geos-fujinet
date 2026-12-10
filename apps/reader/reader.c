/*
 * FujiNet Reader for GEOS, record 0 (reader.h): the menus, the events, loading the screens' records
 */

#include <geos.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "fujinet.h"
#include "ui.h"
#include "font.h"
#include "prefs.h"
#include "reader.h"
#include "readerres.h"          /* grc65's OVERLAY_ADDR, OVERLAY_SIZE */

struct window win = { 18, 194, 4, 315 };
struct window listArea = { 18 + 16, 194 - 14, 4 + 4, 315 - 4 };     /* (win's, inside it) */
ui_list list;
unsigned char want, feedAction, printWhat, codeCols;
char url[256], row[74];   /* (post.c's status line: 73 at most) */
unsigned char (*screenKey)(char key);
unsigned char (*screenClick)(void);
char feedId[9], feedLang[3], feedName[41], feedUrl[160];
char seenKey[7], postKey[20];
unsigned char page;
unsigned postOff;
unsigned char nitems, dropped, storyN;
unsigned used;
char *title[MAXITEMS], *when[MAXITEMS], *itemKey[MAXITEMS], *size[MAXITEMS];

static char progname[17];
static unsigned char loaded, screen;

/* split a line into fields at '|' (in place), returns the count */
unsigned char split(char *line, char **f, unsigned char max)
{
    unsigned char n = 0;
    f[n++] = line;
    for (; *line && n < max; ++line)
        if (*line == '|') {
            *line = 0;
            f[n++] = line + 1;
        }
    return n;
}

const char *query(void)
{
    static char q[72];
    sprintf(q, "region=%s&datefmt=%s&clock=%s&lang=%s%s", prefs.region, prefs.datefmt, prefs.clock,
            feedLang[0] ? feedLang : "en", prefs_charset ? "&charset=geos1" : "");
    return q;
}

unsigned char refind(const char *id, const char *address)
{
    char *p = url + sprintf(url, "%s/v1/reader/find?url=", prefs.server);
    unsigned room = url + sizeof(url) - p;
    int got;
    url_encode(p, address, room);   /* (encoded in place: no buffer of its own) */
    if (strlen(p) + 6 > room)       /* (cut short, maybe: too long for a request) */
        return 0;
    got = http_get(url, FIND_AT, 319);
    /* FEED|<id>|...: the same feed (its address hashes the same) */
    return got > 14 && !strncmp(FIND_AT, "FEED|", 5) && !strncmp(FIND_AT + 5, id, 8);
}

/* a screen's record into the overlay area, from this program's file */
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
        sprintf(row, "Disk error %u", err);
        ui_message(row, progname);
        return 0;
    }
    loaded = rec;
    return 1;
}

/* the screens asked for during an event, each opened from here (record 0) */
static void go(void)
{
    unsigned char s;
    while (want) {
        s = want;
        want = 0;
        if (!load(s))
            return;
        screen = s;
        screenKey = 0;
        screenClick = 0;
        if (s == SCR_FEEDS)
            feeds_open();
        else if (s == SCR_STORIES)
            stories_open();
        else if (s == SCR_PRINT)
            print_run();
        else
            post_open();
    }
}

static void otherPress(void)
{
    if (mouseData & 0x80)
        return;
    if (screenClick)
        screenClick();
    go();
}

static void keyPress(void)
{
    char k = keyData;
    if (screenKey && screenKey(k))
        ;
    else if (screen == SCR_POST && (k == CR || UI_KEY_BACK(k)))
        want = SCR_STORIES;
    else if (screen == SCR_STORIES && UI_KEY_BACK(k))
        want = SCR_FEEDS;
    go();
}

static void menuInfo(void)
{
    GotoFirstMenu();
    ui_about("FujiNet Reader " VERSION, "Feeds, through FujiNet");
}

/* the file menu's print: the post being read (record 4), its page or all of it */
static void __fastcall__ menuPrint(unsigned char n)    /* GEOS passes the item in A */
{
    GotoFirstMenu();
    if (screen != SCR_POST)
        return;
    printWhat = n + 1;
    want = SCR_PRINT;
    go();
}

/* the help menu's keys (record 5) over the screen, whose record is loaded again (not opened: it's as it was) */
static void menuHelp(void)
{
    GotoFirstMenu();
    if (load(SCR_HELP))
        help_run();
    if (!load(screen))
        screenKey = 0, screenClick = 0;
}

static void menuQuit(void)
{
    EnterDeskTop();
}

/* the feeds menu: done by the feeds screen (record 1), which opens for it (feedAction) */
static void __fastcall__ menuFeed(unsigned char n)     /* GEOS passes the item in A */
{
    GotoFirstMenu();
    feedAction = n;
    want = SCR_FEEDS;
    go();
}

static struct menu geosMenu = {
    { 0, 0, 0, 0 }, 1 | VERTICAL,
    { { "Reader info", MENU_ACTION, menuInfo } }
};

static struct menu fileMenu = {
    { 0, 0, 0, 0 }, 3 | VERTICAL,
    {
        { "print page", MENU_ACTION, (void *)menuPrint },
        { "print post", MENU_ACTION, (void *)menuPrint },
        { "quit", MENU_ACTION, menuQuit },
    }
};

static struct menu feedMenu = {
    { 0, 0, 0, 0 }, 4 | VERTICAL,
    {
        { "show feeds", MENU_ACTION, (void *)menuFeed },
        { "add...", MENU_ACTION, (void *)menuFeed },
        { "rename...", MENU_ACTION, (void *)menuFeed },
        { "remove...", MENU_ACTION, (void *)menuFeed },
    }
};

static struct menu helpMenu = {
    { 0, 0, 0, 0 }, 1 | VERTICAL,
    { { "keys", MENU_ACTION, menuHelp } }
};

static struct menu mainMenu = {
    { 0, UI_MENU_H - 1, 0, 0 }, 4 | HORIZONTAL,
    {
        { "geos", SUB_MENU, &geosMenu },
        { "file", SUB_MENU, &fileMenu },
        { "feeds", SUB_MENU, &feedMenu },
        { "help", SUB_MENU, &helpMenu },
    }
};

void main(int argc, char *argv[])
{
    (void)argc;
    strncpy(progname, argv[0], sizeof(progname) - 1);
    ui_background();
    prefs_load();
    font_lang(prefs.lang);
    ui_menu(&mainMenu);
    if (!fn_present()) {
        fn_error = FN_NODRIVER;
        ui_error("FujiNet Reader talks to FujiNet through");
        EnterDeskTop();
    }
    otherPressVec = otherPress;
    keyVector = keyPress;
    want = SCR_FEEDS;
    go();
    MainLoop();
}
