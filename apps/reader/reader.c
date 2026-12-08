/*
 * FujiNet Reader for GEOS, record 0 (reader.h): the menus, the events, loading the screens' records
 */

#include <geos.h>
#include <string.h>
#include <stdlib.h>
#include "fujinet.h"
#include "ui.h"
#include "font.h"
#include "prefs.h"
#include "article.h"
#include "reader.h"
#include "readerres.h"          /* grc65's OVERLAY_ADDR, OVERLAY_SIZE */

struct window win = { 18, 194, 4, 315 };
struct window listArea;
ui_list list;
unsigned char want;
char url[256], row[100];
char feedId[16], feedRegion[4], feedName[32];
unsigned char nitems, dropped, storyN;
unsigned used;
char *title[MAXITEMS], *when[MAXITEMS], *summary[MAXITEMS], *picId[MAXITEMS];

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
        strcpy(row, "Disk error ");
        utoa(err, row + 11, 10);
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
        if (s == SCR_FEEDS)
            feeds_open();
        else if (s == SCR_STORIES)
            stories_open();
        else
            story_open();
    }
}

static void otherPress(void)
{
    if (mouseData & 0x80)
        return;
    if (screen == SCR_STORY) {
        if (!ui_article_click())
            want = SCR_STORIES;
    } else
        ui_list_click(&list);
    go();
}

static void keyPress(void)
{
    char k = keyData;
    if (screen == SCR_STORY) {
        if (!ui_article_key(k) && (k == CR || k == KEY_ESC || k == ' '))
            want = SCR_STORIES;
    } else if (screen == SCR_STORIES && k == KEY_ESC)
        want = SCR_FEEDS;
    else
        ui_list_key(&list, k);
    go();
}

static void menuInfo(void)
{
    GotoFirstMenu();
    ui_about("FujiNet Reader " VERSION, "Feeds, through FujiNet");
}

static void menuFeeds(void)
{
    GotoFirstMenu();
    want = SCR_FEEDS;
    go();
}

static void menuQuit(void)
{
    EnterDeskTop();
}

static struct menu geosMenu = {
    { 0, 0, 0, 0 }, 1 | VERTICAL,
    { { "Reader info", MENU_ACTION, menuInfo } }
};

static struct menu fileMenu = {
    { 0, 0, 0, 0 }, 2 | VERTICAL,
    {
        { "feeds", MENU_ACTION, menuFeeds },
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
    listArea.top = win.top + 16;
    listArea.bot = win.bot - 14;
    listArea.left = win.left + 4;
    listArea.right = win.right - 4;
    ui_list_init(&list, &listArea);
    ui_page.area = listArea;
    otherPressVec = otherPress;
    keyVector = keyPress;
    want = SCR_FEEDS;
    go();
    MainLoop();
}
