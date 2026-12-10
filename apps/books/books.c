/*
 * FujiNet Books for GEOS, record 0 (books.h): the menus, the events, the colours, loading the screens' records
 */

#include <geos.h>
#include <string.h>
#include <stdio.h>
#include "fujinet.h"
#include "ui.h"
#include "prefs.h"
#include "books.h"
#include "booksres.h"           /* grc65's OVERLAY_ADDR, OVERLAY_SIZE */

struct window win = { 18, 194, 4, 315 };
unsigned char want, pick;
char url[200], row[80];
unsigned char (*screenKey)(char key);
unsigned char (*screenClick)(void);
unsigned bookId;
char bookTitle[48];
unsigned page, pages;

static char progname[17];
static unsigned char loaded, screen;

/* the colours: the background (GTIA's hue and brightness) and the text's brightness. GEOS's blue first; a smaller
   step between the two softens the colour fringes a TV's composite input puts on thin strokes */
static const unsigned char colours[4][2] = {
    { 0x9a, 0x94 },             /* GEOS */
    { 0x0c, 0x02 },             /* paper: grey, dark text */
    { 0x2c, 0x24 },             /* sepia: warm, soft */
    { 0x02, 0x0c },             /* night: light text on dark */
};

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

void book_font(void)
{
    LoadCharSet((struct fontdesc *)FONT_AT);
}

/* a record of this program's file to memory */
static unsigned char read_record(unsigned char rec, char *to, unsigned size)
{
    unsigned char err = OpenRecordFile(progname);
    if (!err)
        err = PointRecord(rec);
    if (!err)
        err = ReadRecord(to, size);
    CloseRecordFile();
    if (err) {
        sprintf(row, "Disk error %u", err);
        ui_message(row, progname);
        return 0;
    }
    return 1;
}

/* a screen's record into the overlay area */
static unsigned char load(unsigned char rec)
{
    if (loaded == rec)
        return 1;
    loaded = 0;
    if (!read_record(rec, OVERLAY_ADDR, (unsigned)OVERLAY_SIZE))
        return 0;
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
        if (s == SCR_CATALOG)
            catalog_open();
        else
            page_open();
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
    else if (screen == SCR_PAGE && UI_KEY_BACK(k))
        want = SCR_CATALOG;
    go();
}

static void menuInfo(void)
{
    GotoFirstMenu();
    ui_about("FujiNet Books " VERSION, "Classic SF and fantasy, through FujiNet");
}

static void menuQuit(void)
{
    screen_colors(colours[0][0], colours[0][1]);
    EnterDeskTop();
}

static void __fastcall__ menuColour(unsigned char n)   /* GEOS passes the item in A */
{
    GotoFirstMenu();
    screen_colors(colours[n][0], colours[n][1]);
}

static void menuShelf(void)
{
    GotoFirstMenu();
    want = SCR_CATALOG;
    go();
}

static struct menu geosMenu = {
    { 0, 0, 0, 0 }, 1 | VERTICAL,
    { { "Books info", MENU_ACTION, menuInfo } }
};

static struct menu fileMenu = {
    { 0, 0, 0, 0 }, 2 | VERTICAL,
    {
        { "shelf", MENU_ACTION, menuShelf },
        { "quit", MENU_ACTION, menuQuit },
    }
};

static struct menu colourMenu = {
    { 0, 0, 0, 0 }, 4 | VERTICAL,
    {
        { "GEOS blue", MENU_ACTION, (void *)menuColour },
        { "paper", MENU_ACTION, (void *)menuColour },
        { "sepia", MENU_ACTION, (void *)menuColour },
        { "night", MENU_ACTION, (void *)menuColour },
    }
};

static struct menu mainMenu = {
    { 0, UI_MENU_H - 1, 0, 0 }, 3 | HORIZONTAL,
    {
        { "geos", SUB_MENU, &geosMenu },
        { "file", SUB_MENU, &fileMenu },
        { "colours", SUB_MENU, &colourMenu },
    }
};

void main(int argc, char *argv[])
{
    (void)argc;
    strncpy(progname, argv[0], sizeof(progname) - 1);
    ui_background();
    prefs_load();
    if (!read_record(SCR_FONT, FONT_AT, FONT_MAX))
        EnterDeskTop();
    ui_menu(&mainMenu);
    if (!fn_present()) {
        fn_error = FN_NODRIVER;
        ui_error("FujiNet Books talks to FujiNet through");
        EnterDeskTop();
    }
    otherPressVec = otherPress;
    keyVector = keyPress;
    want = SCR_CATALOG;
    go();
    MainLoop();
}
