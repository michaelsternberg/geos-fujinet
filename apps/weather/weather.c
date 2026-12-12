/*
 * Weather for GEOS: now and the forecast from today on for a place, from the apps' server
 * (server/geosnet/weather.py), which asks Open-Meteo; units, date and time as the region writes them, and the
 * place, in FujiNet Prefs. The forecast shows three days a page: |< < > >| (or the cursor keys) turn the pages.
 *
 *   GET <server>/v1/geo?q=<name or postal code>      GEO|1, PLACE|lat|lon|name...
 *   GET <server>/v1/weather?lat=..&lon=..&name=..&days=15
 *                                                    WX|1, LOC|name, NOW|icon|temp|desc|feels|wind|humidity|updated,
 *                                                    GUST|gusts, DAY|icon|day|high|low|desc|precipitation|chance
 *                                                    (from today)
 */

#include <geos.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "fujinet.h"
#include "ui.h"
#include "font.h"
#include "prefs.h"
#include "wx.h"

#define VERSION "1.1"
#define MAXPLACES 10
#define MAXDAYS 15          /* the forecast asked for */
#define PERPAGE 3

static struct window win = { 18, 194, 4, 315 };
static struct window listArea;
static ui_list places;
/* $6000-$7BFF (FONT_RAM after it): the server's answer (data, $6000-$77FF), then the text buffers ($7800-) */
#define data FREE_RAM
#define DATA_SIZE 0x1800
struct bufs {
    char url[256];          /* FujiNet's devicespec at most: server, request, query */
    char line[90];
    char title[60];         /* the window's */
    char name[60];          /* the place, URL encoded */
    char q[32], qe[64];     /* a place asked for, and URL encoded */
    char *plat[MAXPLACES], *plon[MAXPLACES], *pname[MAXPLACES];     /* places found, in data */
    char *dayLine[MAXDAYS]; /* the forecast's DAY lines in data, split (fields 0-terminated) */
};
#define buf (*(struct bufs *)(FREE_RAM + DATA_SIZE))
typedef char bufs_fit[(DATA_SIZE + sizeof(struct bufs) <= FREE_RAM_SIZE) ? 1 : -1];
#define url buf.url
#define line buf.line
#define plat buf.plat
#define plon buf.plon
#define pname buf.pname
#define dayLine buf.dayLine
static char *f[9];
static unsigned char picking;           /* the place list is shown */
static unsigned char ndays, page;

static void menuInfo(void);
static void menuRefresh(void);
static void menuQuit(void);
static void menuPlace(void);
static void __fastcall__ menuRegion(unsigned char n);   /* GEOS passes the item in A */
static void __fastcall__ menuLang(unsigned char n);
static void __fastcall__ menuTemp(unsigned char n);
static void __fastcall__ menuWind(unsigned char n);
static void __fastcall__ menuClock(unsigned char n);
static void menuServer(void);

static struct menu geosMenu = {
    { 0, 0, 0, 0 }, 1 | VERTICAL,
    { { "Weather info", MENU_ACTION, menuInfo } }
};

static struct menu fileMenu = {
    { 0, 0, 0, 0 }, 2 | VERTICAL,
    {
        { "refresh", MENU_ACTION, menuRefresh },
        { "quit", MENU_ACTION, menuQuit },
    }
};

static struct menu placeMenu = {
    { 0, 0, 0, 0 }, 1 | VERTICAL,
    { { "change place...", MENU_ACTION, menuPlace } }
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

static const char *temps[2] = { "c", "f" };
static char tempLabel[2][16];
static struct menu tempMenu = {
    { 0, 0, 0, 0 }, 2 | VERTICAL,
    { { tempLabel[0], MENU_ACTION, (void *)menuTemp }, { tempLabel[1], MENU_ACTION, (void *)menuTemp } }
};

static const char *winds[3] = { "kmh", "mph", "ms" };
static char windLabel[3][10];
static struct menu windMenu = {
    { 0, 0, 0, 0 }, 3 | VERTICAL,
    {
        { windLabel[0], MENU_ACTION, (void *)menuWind }, { windLabel[1], MENU_ACTION, (void *)menuWind },
        { windLabel[2], MENU_ACTION, (void *)menuWind },
    }
};

static const char *clocks[2] = { "12", "24" };
static char clockLabel[2][12];
static struct menu clockMenu = {
    { 0, 0, 0, 0 }, 2 | VERTICAL,
    { { clockLabel[0], MENU_ACTION, (void *)menuClock }, { clockLabel[1], MENU_ACTION, (void *)menuClock } }
};

static struct menu optionsMenu = {
    { 0, 0, 0, 0 }, 6 | VERTICAL,
    {
        { "region", SUB_MENU, &regionMenu },
        { "language", SUB_MENU, &langMenu },
        { "temperature", SUB_MENU, &tempMenu },
        { "wind", SUB_MENU, &windMenu },
        { "clock", SUB_MENU, &clockMenu },
        { "server...", MENU_ACTION, menuServer },
    }
};

static struct menu mainMenu = {
    { 0, UI_MENU_H - 1, 0, 0 }, 4 | HORIZONTAL,
    {
        { "geos", SUB_MENU, &geosMenu },
        { "file", SUB_MENU, &fileMenu },
        { "place", SUB_MENU, &placeMenu },
        { "options", SUB_MENU, &optionsMenu },
    }
};

static void mark(char *label, const char *cur, const char *val, const char *name)
{
    sprintf(label, "%c%s", strcmp(cur, val) ? ' ' : '*', name);
}

static void labels(void)
{
    static const char *rn[4] = { "United States", "Canada", "United Kingdom", "Europe" };
    static const char *ln[NLANG] = { "English", "Deutsch", "Francais", "Espanol", "Italiano", "Polski",
                                         "Cestina" };
    static const char *tn[2] = { "Celsius", "Fahrenheit" };
    static const char *wn[3] = { "km/h", "mph", "m/s" };
    static const char *cn[2] = { "12 hour", "24 hour" };
    unsigned char i;

    for (i = 0; i < 4; ++i)
        mark(regionLabel[i], prefs.region, regions[i], rn[i]);
    for (i = 0; i < NLANG; ++i)
        mark(langLabel[i], prefs.lang, langs[i], ln[i]);
    for (i = 0; i < 2; ++i)
        mark(tempLabel[i], prefs.temp, temps[i], tn[i]);
    for (i = 0; i < 3; ++i)
        mark(windLabel[i], prefs.wind, winds[i], wn[i]);
    for (i = 0; i < 2; ++i)
        mark(clockLabel[i], prefs.clock, clocks[i], cn[i]);
    ui_menu_layout(&mainMenu);      /* the menus' sizes for their new items */
}

static unsigned char split(char *s, unsigned char max)
{
    unsigned char n = 0;
    f[n++] = s;
    for (; *s && n < max; ++s)
        if (*s == '|') {
            *s = 0;
            f[n++] = s + 1;
        }
    return n;
}

static const unsigned char *picture(const char *name)
{
    if (!strcmp(name, "sun")) return wx_sun;
    if (!strcmp(name, "moon")) return wx_moon;
    if (!strcmp(name, "partly")) return wx_partly;
    if (!strcmp(name, "fog")) return wx_fog;
    if (!strcmp(name, "drizzle")) return wx_drizzle;
    if (!strcmp(name, "rain")) return wx_rain;
    if (!strcmp(name, "snow")) return wx_snow;
    if (!strcmp(name, "storm")) return wx_storm;
    return wx_cloud;
}

static void drawPicture(const char *name, unsigned x, unsigned char y)
{
    static struct iconpic pic;
    pic.pic_ptr = (char *)picture(name);
    pic.x = x / 8;
    pic.y = y;
    pic.width = WX_SUN_W;
    pic.height = WX_SUN_H;
    BitmapUp(&pic);
}

/* the server's answer into data, lines split; returns the number of lines or -1 */
static int get(const char *what)
{
    int got = http_get(url, data, DATA_SIZE);
    if (got < 0) {
        ui_status(&win, "");
        ui_net_error(what, prefs.server);
        return -1;
    }
    return got;
}

/* next line of data from p (0-terminated in place), NULL at the end */
static char *nextLine(char **p)
{
    char *s = *p, *nl;
    if (!s || !*s)
        return 0;
    nl = strchr(s, '\n');
    if (nl) {
        *nl = 0;
        *p = nl + 1;
    } else {
        *p = 0;
    }
    return s;
}

/* field k of a split line */
static char *field(char *s, unsigned char k)
{
    while (k--)
        s += strlen(s) + 1;
    return s;
}

/* the forecast area, and the row of page buttons under it */
#define DAYS_TOP (win.top + 63)
#define NAV_Y (win.top + 158)            /* the buttons' baseline */
#define NAV_W 18
static const char *navText[4] = { "|<", "<", ">", ">|" };

static unsigned navX(unsigned char b)
{
    return b < 2 ? win.left + 8 + b * (NAV_W + 4) : win.right - 8 - (4 - b) * (NAV_W + 4) + 4;
}

static struct window r;

static void drawDays(void)
{
    unsigned char i, n, x, b, last;
    char *d;

    SetPattern(0);
    r.top = DAYS_TOP;
    r.bot = NAV_Y + 3;
    r.left = win.left + 1;
    r.right = win.right - 1;
    InitDrawWindow(&r);
    Rectangle();
    for (i = 0; i < PERPAGE; ++i) {
        n = page * PERPAGE + i;
        if (n >= ndays)
            break;
        d = dayLine[n];
        /* a day: name, picture, high/low, description, precipitation and its chance */
        x = (unsigned char)(win.left + 8 + i * 102);
        sprintf(line, CBOLDON "%s" CPLAINTEXT, field(d, 2));
        ui_text(line, win.top + 76, x + 4);
        drawPicture(field(d, 1), x + 8, win.top + 82);
        sprintf(line, CBOLDON "%s" CPLAINTEXT " / %s", field(d, 3), field(d, 4));
        ui_text(line, win.top + 120, x + 4);
        ui_text_fit(field(d, 5), win.top + 132, x + 4, 94);
        sprintf(line, "%s %s", field(d, 6), field(d, 7));
        ui_text_fit(line, win.top + 144, x + 4, 94);
    }
    if (ndays <= PERPAGE)
        return;
    for (b = 0; b < 4; ++b) {
        r.top = NAV_Y - 8;
        r.bot = NAV_Y + 2;
        r.left = navX(b);
        r.right = r.left + NAV_W - 1;
        InitDrawWindow(&r);
        FrameRectangle(0xff);
        ui_text(navText[b], NAV_Y, r.left + (NAV_W - ui_width(navText[b])) / 2);
    }
    last = page * PERPAGE + PERPAGE;
    if (last > ndays)
        last = ndays;
    sprintf(line, "%u-%u / %u", page * PERPAGE + 1, last, ndays);
    ui_text(line, NAV_Y, (win.left + win.right - ui_width(line)) / 2);
}

static unsigned char pages(void)
{
    return (ndays + PERPAGE - 1) / PERPAGE;
}

/* b: 0 first, 1 previous, 2 next, 3 last */
static void turn(unsigned char b)
{
    unsigned char p = page;
    switch (b) {
    case 0: p = 0; break;
    case 1: if (p) --p; break;
    case 2: if (p + 1 < pages()) ++p; break;
    case 3: p = pages() - 1; break;
    }
    if (p != page) {
        page = p;
        drawDays();
    }
}

/* the lines right of the temperature: n 0-3 */
static void detail(const char *s, unsigned char n)
{
    ui_text_fit(s, win.top + 27 + n * 10, win.left + 184, win.right - win.left - 190);
}

static void showWeather(void)
{
    char *p = data, *s;
    unsigned char k;

    picking = 0;
    ndays = 0;
    page = 0;
    if (!prefs.lat[0]) {
        ui_window(&win, "Weather");
        ui_text("Pick a place: \"place\", \"change place...\"", win.top + 40, win.left + 20);
        return;
    }
    ui_window(&win, "Weather");
    ui_status(&win, "Getting the weather...");
    url_encode(buf.name, prefs.place, sizeof(buf.name));
    sprintf(url, "%s/v1/weather?lat=%s&lon=%s&name=%s&days=%u&%s", prefs.server, prefs.lat, prefs.lon,
            buf.name, MAXDAYS, prefs_query());
    if (get("Can't get the weather.") < 0)
        return;
    while ((s = nextLine(&p)) != 0) {
        if (!strncmp(s, "LOC|", 4)) {
            sprintf(buf.title, "Weather - %.40s", s + 4);
            ui_window(&win, buf.title);
        } else if (!strncmp(s, "NOW|", 4) && split(s, 8) == 8) {
            /* now: picture, temperature, description, feels like, wind, humidity */
            drawPicture(f[1], win.left + 20, win.top + 22);
            sprintf(line, CBOLDON COUTLINEON "%s" CPLAINTEXT, f[2]);
            ui_text(line, win.top + 36, win.left + 64);
            sprintf(line, CBOLDON "%s" CPLAINTEXT, f[3]);
            ui_text_fit(line, win.top + 50, win.left + 64, 110);
            /* feels like, wind (where from, speed), humidity, and the gusts (GUST) under them */
            for (k = 0; k < 3; ++k)
                detail(f[4 + k], k);
            ui_status(&win, f[7]);
            HorizontalLine(0xff, win.top + 62, win.left + 8, win.right - 8);
        } else if (!strncmp(s, "GUST|", 5)) {
            detail(s + 5, 3);
        } else if (!strncmp(s, "DAY|", 4) && ndays < MAXDAYS && split(s, 8) == 8) {
            dayLine[ndays++] = s;
        } else if (!strncmp(s, "ERR|", 4)) {
            ui_status(&win, "");
            ui_message("The server says:", s + 4);
        }
    }
    if (ndays)
        drawDays();
}

static const char *placeItem(unsigned char n)
{
    return pname[n];
}

static void choose(unsigned char n)
{
    strncpy(prefs.place, pname[n], sizeof(prefs.place) - 1);
    strncpy(prefs.lat, plat[n], sizeof(prefs.lat) - 1);
    strncpy(prefs.lon, plon[n], sizeof(prefs.lon) - 1);
    prefs_save();
    showWeather();
}

static void askPlace(void)
{
    char *q = buf.q, *qe = buf.qe;
    char *p = data, *s;
    unsigned char n = 0;

    q[0] = 0;
    if (!ui_ask("City, or postal code:", q, 30) || !q[0]) {
        showWeather();
        return;
    }
    ui_window(&win, "Weather - places");
    ui_status(&win, "Looking for the place...");
    url_encode(qe, q, sizeof(buf.qe));
    sprintf(url, "%s/v1/geo?q=%s&lang=%s%s", prefs.server, qe, prefs.lang, prefs_charset ? "&charset=geos1" : "");
    if (get("Can't look up places.") < 0)
        return;
    while ((s = nextLine(&p)) != 0) {
        if (!strncmp(s, "PLACE|", 6) && n < MAXPLACES && split(s, 4) == 4) {
            plat[n] = f[1];
            plon[n] = f[2];
            pname[n++] = f[3];
        } else if (!strncmp(s, "ERR|", 4)) {
            ui_status(&win, "");
            ui_message(s + 4, q);
        }
    }
    if (n == 0) {
        showWeather();
        return;
    }
    if (n == 1) {
        choose(0);
        return;
    }
    /* more places of that name: the user picks one */
    picking = 1;
    ui_text(CBOLDON "Which one? Double click it." CPLAINTEXT, win.top + 26, win.left + 10);
    places.count = n;
    places.top = 0;
    places.sel = 0;
    ui_list_draw(&places);
    ui_status(&win, "");
}

static void opened(unsigned char n)
{
    if (n != 0xff)
        choose(n);
}

static void otherPress(void)
{
    unsigned char b;
    if (mouseData & 0x80)
        return;
    if (picking) {
        ui_list_click(&places);
        return;
    }
    if (ndays <= PERPAGE || mouseYPos < NAV_Y - 8 || mouseYPos > NAV_Y + 2)
        return;
    for (b = 0; b < 4; ++b)
        if (mouseXPos >= navX(b) && mouseXPos < navX(b) + NAV_W)
            turn(b);
}

static void keyPress(void)
{
    if (picking)
        ui_list_key(&places, keyData);
    else if (keyData == KEY_LEFT || keyData == '+')
        turn(1);
    else if (keyData == KEY_RIGHT || keyData == '*')
        turn(2);
}

static void changed(void)
{
    prefs_save();
    labels();
    showWeather();
}

static void menuInfo(void)
{
    GotoFirstMenu();
    ui_about("Weather " VERSION, "Forecasts by Open-Meteo.com");
}

static void menuRefresh(void)
{
    GotoFirstMenu();
    showWeather();
}

static void menuQuit(void)
{
    EnterDeskTop();
}

static void menuPlace(void)
{
    GotoFirstMenu();
    askPlace();
}

static void __fastcall__ menuRegion(unsigned char n)
{
    GotoFirstMenu();
    prefs_region(regions[n]);
    changed();
}

static void __fastcall__ menuLang(unsigned char n)
{
    GotoFirstMenu();
    strcpy(prefs.lang, langs[n]);
    font_lang(prefs.lang);
    changed();
}

static void __fastcall__ menuTemp(unsigned char n)
{
    GotoFirstMenu();
    strcpy(prefs.temp, temps[n]);
    changed();
}

static void __fastcall__ menuWind(unsigned char n)
{
    GotoFirstMenu();
    strcpy(prefs.wind, winds[n]);
    changed();
}

static void __fastcall__ menuClock(unsigned char n)
{
    GotoFirstMenu();
    strcpy(prefs.clock, clocks[n]);
    changed();
}

static void menuServer(void)
{
    static char s[48];
    GotoFirstMenu();
    strcpy(s, prefs.server);
    if (ui_ask("Server (N:HTTPS://host):", s, sizeof(s) - 1) && s[0]) {
        strcpy(prefs.server, s);
        changed();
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
        ui_error("Weather talks to FujiNet through");
        EnterDeskTop();
    }
    listArea.top = win.top + 32;
    listArea.bot = win.bot - 14;
    listArea.left = win.left + 8;
    listArea.right = win.right - 8;
    ui_list_init(&places, &listArea);
    places.item = placeItem;
    places.opened = opened;
    otherPressVec = otherPress;
    keyVector = keyPress;
    if (prefs.lat[0])
        showWeather();
    else
        askPlace();
    MainLoop();
}
