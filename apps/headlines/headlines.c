/*
 * Headlines for GEOS: headlines from the apps' server (server/geosnet/headlines.py), which reads the sources' feeds
 *
 *   GET <server>/v1/headlines?src=<id>&n=12&region=..&lang=..   HEADLINES|1, SRC|id|name..., FEED|id|name|updated,
 *                                                          ITEM|headline|when|summary...
 */

#include <geos.h>
#include <string.h>
#include <stdio.h>
#include "fujinet.h"
#include "ui.h"
#include "font.h"
#include "prefs.h"

#define VERSION "1.2"
#define MAXITEMS 15
#define MAXSRC 8

static struct window win = { 18, 194, 4, 315 };
static struct window listArea;
static ui_list heads;
#define data FREE_RAM   /* the server's answer, FREE_RAM_SIZE bytes */
static char *title[MAXITEMS], *when[MAXITEMS], *summary[MAXITEMS];
static unsigned char nitems;
static char *srcId[MAXSRC], *srcName[MAXSRC];
static unsigned char nsrc;
static char feedName[32], updated[24];
static char url[256];      /* FujiNet's devicespec at most: server, request, query */
static char row[100];
static unsigned char reading = 0xff;     /* the item being read, 0xff: the headlines */

static void menuInfo(void);
static void menuRefresh(void);
static void menuHeadlines(void);
static void menuQuit(void);
static void __fastcall__ menuSource(unsigned char n);   /* GEOS passes the item in A */
static void __fastcall__ menuRegion(unsigned char n);   /* GEOS passes the item in A */
static void __fastcall__ menuLang(unsigned char n);   /* GEOS passes the item in A */
static void menuServer(void);

static struct menu geosMenu = {
    { 0, 0, 0, 0 }, 1 | VERTICAL,
    { { "Headlines info", MENU_ACTION, menuInfo } }
};

static struct menu fileMenu = {
    { 0, 0, 0, 0 }, 3 | VERTICAL,
    {
        { "refresh", MENU_ACTION, menuRefresh },
        { "headlines", MENU_ACTION, menuHeadlines },
        { "quit", MENU_ACTION, menuQuit },
    }
};

/* the region's sources, from the server */
static char srcLabel[MAXSRC][22];
static struct menu sourceMenu = {
    { 0, 0, 0, 0 }, 1 | VERTICAL,
    {
        { srcLabel[0], MENU_ACTION, (void *)menuSource }, { srcLabel[1], MENU_ACTION, (void *)menuSource },
        { srcLabel[2], MENU_ACTION, (void *)menuSource }, { srcLabel[3], MENU_ACTION, (void *)menuSource },
        { srcLabel[4], MENU_ACTION, (void *)menuSource }, { srcLabel[5], MENU_ACTION, (void *)menuSource },
        { srcLabel[6], MENU_ACTION, (void *)menuSource }, { srcLabel[7], MENU_ACTION, (void *)menuSource },
    }
};

static const char *regions[4] = { "us", "ca", "uk", "eu" };
static char regionLabel[4][20];
static struct menu regionMenu = {
    { 0, 0, 0, 0 }, 4 | VERTICAL,
    {
        { regionLabel[0], MENU_ACTION, (void *)menuRegion }, { regionLabel[1], MENU_ACTION, (void *)menuRegion },
        { regionLabel[2], MENU_ACTION, (void *)menuRegion }, { regionLabel[3], MENU_ACTION, (void *)menuRegion },
    }
};

#define NLANG 7
static const char *langs[NLANG] = { "en", "de", "fr", "es", "it", "pl", "cs" };
static char langLabel[NLANG][14];
static struct menu langMenu = {
    { 0, 0, 0, 0 }, NLANG | VERTICAL,
    {
        { langLabel[0], MENU_ACTION, (void *)menuLang }, { langLabel[1], MENU_ACTION, (void *)menuLang },
        { langLabel[2], MENU_ACTION, (void *)menuLang }, { langLabel[3], MENU_ACTION, (void *)menuLang },
        { langLabel[4], MENU_ACTION, (void *)menuLang }, { langLabel[5], MENU_ACTION, (void *)menuLang },
        { langLabel[6], MENU_ACTION, (void *)menuLang },
    }
};

static struct menu optionsMenu = {
    { 0, 0, 0, 0 }, 3 | VERTICAL,
    {
        { "region", SUB_MENU, &regionMenu },
        { "edition", SUB_MENU, &langMenu },
        { "server...", MENU_ACTION, menuServer },
    }
};

static struct menu mainMenu = {
    { 0, UI_MENU_H - 1, 0, 0 }, 4 | HORIZONTAL,
    {
        { "geos", SUB_MENU, &geosMenu },
        { "file", SUB_MENU, &fileMenu },
        { "source", SUB_MENU, &sourceMenu },
        { "options", SUB_MENU, &optionsMenu },
    }
};

/* "*" in front of the current choice, as DeskTop marks its options */
static void labels(void)
{
    static const char *rn[4] = { "United States", "Canada", "United Kingdom", "Europe" };
    static const char *ln[NLANG] = { "English", "Deutsch", "Francais", "Espanol", "Italiano", "Polski",
                                         "Cestina" };
    unsigned char i;

    for (i = 0; i < 4; ++i)
        sprintf(regionLabel[i], "%c%s", strcmp(prefs.region, regions[i]) ? ' ' : '*', rn[i]);
    for (i = 0; i < NLANG; ++i)
        sprintf(langLabel[i], "%c%s", strcmp(prefs.lang, langs[i]) ? ' ' : '*', ln[i]);
    for (i = 0; i < nsrc; ++i)
        sprintf(srcLabel[i], "%c%.19s", strcmp(feedName, srcName[i]) ? ' ' : '*', srcName[i]);
    if (!nsrc)
        strcpy(srcLabel[0], " (none yet)");
    sourceMenu.number = (nsrc ? nsrc : 1) | VERTICAL;
    ui_menu_layout(&mainMenu);      /* the menus' sizes for their new items (a short one left text behind) */
}

/* split a line into fields at '|' (in place), returns the count */
static unsigned char split(char *line, char **f, unsigned char max)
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

static const char *headItem(unsigned char n)
{
    if (when[n][0])
        sprintf(row, "%s  %.80s", when[n], title[n]);
    else
        sprintf(row, "%.90s", title[n]);
    return row;
}

/* two columns: when (as wide as the widest of them) and the headline */
static unsigned char whenW;

static void headRow(unsigned char n, unsigned char y, unsigned left, unsigned right)
{
    ui_text_fit(when[n], y, left, whenW);
    ui_text_fit(title[n], y, left + whenW, right - left - whenW);
}

static void columns(void)
{
    unsigned char i;
    unsigned w;
    whenW = 0;
    for (i = 0; i < nitems; ++i) {
        w = ui_width(when[i]);
        if (w > whenW)
            whenW = (unsigned char)w;
    }
    if (whenW)
        whenW += 8;
}

static void layout(void)
{
    listArea.top = win.top + 16;
    listArea.bot = win.bot - 14;
    listArea.left = win.left + 4;
    listArea.right = win.right - 4;
}

static void showHeadlines(void)
{
    static char t[48];
    reading = 0xff;
    sprintf(t, "Headlines - %s", feedName[0] ? feedName : "");
    ui_window(&win, t);
    ui_list_draw(&heads);
    if (updated[0]) {
        sprintf(row, "%u headlines, %s", nitems, updated);
        ui_status(&win, row);
    }
}

static void showItem(unsigned char n)
{
    unsigned char y, used;
    reading = n;
    ui_window(&win, feedName);
    sprintf(row, CBOLDON "%.97s", title[n]);
    used = ui_wrap(row, win.top + 26, win.left + 10, win.right - win.left - 20, 11, 3);
    y = win.top + 26 + used * 11 + 4;
    if (when[n][0]) {
        ui_text(when[n], y, win.left + 10);
        y += 14;
    }
    ui_wrap(summary[n], y, win.left + 10, win.right - win.left - 20, 11, (win.bot - 16 - y) / 11);
    ui_status(&win, "Click or RETURN for the headlines");
}

static void load(void)
{
    static char srcq[24];
    static char *f[5];
    char *p, *nl;
    int got;

    nitems = 0;
    nsrc = 0;
    updated[0] = 0;
    heads.count = 0;
    heads.top = 0;
    heads.sel = 0xff;
    ui_window(&win, "Headlines");
    ui_status(&win, "Getting the headlines...");
    url_encode(srcq, prefs.headlines, sizeof(srcq));
    sprintf(url, "%s/v1/headlines?n=%u&src=%s&%s", prefs.server, MAXITEMS, srcq, prefs_query());
    got = http_get(url, data, FREE_RAM_SIZE);
    if (got < 0) {
        ui_status(&win, "");
        ui_net_error("Can't get the headlines.", prefs.server);
        showHeadlines();
        return;
    }
    for (p = data; p && *p; p = nl) {
        nl = strchr(p, '\n');
        if (nl)
            *nl++ = 0;      /* nl: the next line, or NULL after the last */
        if (!strncmp(p, "SRC|", 4) && nsrc < MAXSRC) {
            split(p, f, 3);
            srcId[nsrc] = f[1];
            srcName[nsrc++] = f[2];
        } else if (!strncmp(p, "FEED|", 5)) {
            split(p, f, 4);
            strncpy(feedName, f[2], sizeof(feedName) - 1);
            strncpy(updated, f[3], sizeof(updated) - 1);
            if (!prefs.headlines[0])
                strncpy(prefs.headlines, f[1], sizeof(prefs.headlines) - 1);
        } else if (!strncmp(p, "ITEM|", 5) && nitems < MAXITEMS) {
            if (split(p, f, 4) == 4) {
                title[nitems] = f[1];
                when[nitems] = f[2];
                summary[nitems++] = f[3];
            }
        } else if (!strncmp(p, "ERR|", 4)) {
            ui_message("The server says:", p + 4);
        }
    }
    heads.count = nitems;
    columns();
    labels();
    showHeadlines();
}

static void picked(unsigned char n)
{
    (void)n;
}

static void opened(unsigned char n)
{
    if (n != 0xff)
        showItem(n);
}

static void otherPress(void)
{
    if (mouseData & 0x80)
        return;
    if (reading != 0xff) {
        showHeadlines();
        return;
    }
    ui_list_click(&heads);
}

static void keyPress(void)
{
    if (reading != 0xff) {
        if (keyData == CR || keyData == KEY_ESC || keyData == ' ')
            showHeadlines();
        return;
    }
    ui_list_key(&heads, keyData);
}

static void menuInfo(void)
{
    GotoFirstMenu();
    ui_about("Headlines " VERSION, "From news sources, through FujiNet");
}

static void menuRefresh(void)
{
    GotoFirstMenu();
    load();
}

static void menuHeadlines(void)
{
    GotoFirstMenu();
    showHeadlines();
}

static void menuQuit(void)
{
    EnterDeskTop();
}

static void __fastcall__ menuSource(unsigned char n)
{
    GotoFirstMenu();
    if (n < nsrc) {
        strncpy(prefs.headlines, srcId[n], sizeof(prefs.headlines) - 1);
        prefs_save();
        load();
    }
}

static void __fastcall__ menuRegion(unsigned char n)
{
    GotoFirstMenu();
    prefs_region(regions[n]);
    prefs_save();
    load();
}

static void __fastcall__ menuLang(unsigned char n)
{
    GotoFirstMenu();
    strcpy(prefs.lang, langs[n]);
    font_lang(prefs.lang);
    prefs.headlines[0] = 0;
    prefs_save();
    load();
}

static void menuServer(void)
{
    static char s[48];
    GotoFirstMenu();
    strcpy(s, prefs.server);
    if (ui_ask("Server (N:HTTPS://host):", s, sizeof(s) - 1) && s[0]) {
        strcpy(prefs.server, s);
        prefs_save();
        load();
    }
}

void main(void)
{
    ui_background();
    prefs_load();
    font_lang(prefs.lang);
    labels();
    ui_menu(&mainMenu);
    if (!fn_present()) {
        fn_error = FN_NODRIVER;
        ui_error("Headlines talks to FujiNet through");
        EnterDeskTop();
    }
    layout();
    ui_list_init(&heads, &listArea);
    heads.item = headItem;
    heads.draw = headRow;
    heads.picked = picked;
    heads.opened = opened;
    otherPressVec = otherPress;
    keyVector = keyPress;
    load();
    MainLoop();
}
