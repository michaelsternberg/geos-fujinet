/*
 * Scores for GEOS: a league's games and scores from the apps' server (server/geosnet/scores.py, from ESPN), one
 * league at a time: the others' scores stay unseen, the league menu only has their names and how many games
 *
 *   GET <server>/v1/scores?league=<id>&region=..   SCORES|1, LG|id|name|games..., LEAGUE|id|name|updated|zone,
 *                                                  DAY|date, G|id|team|score|sep|score|team|status...
 *   GET <server>/v1/game?league=<id>&id=<game>     GAME|1, HEAD|team|score|sep|score|team|status|when,
 *                                                  COLS|..., ROW|..., SEC|heading, TXT|line...
 */

#include <geos.h>
#include <string.h>
#include <stdio.h>
#include "fujinet.h"
#include "ui.h"
#include "font.h"
#include "prefs.h"

#define VERSION "1.0"
#define MAXROWS 80      /* the scores' rows (days and games) */
#define MAXPAGE 90      /* a game page's rows */
#define MAXLG 8
#define MAXCOLS 16      /* the line score's columns: the team, periods, total */

static struct window win = { 18, 194, 4, 315 };
static struct window listArea;
static ui_list games, page;

/* the scores in the first part of FREE_RAM, a game's page in the rest */
#define LISTSIZE 0x0c00
#define data FREE_RAM
#define gdata (FREE_RAM + LISTSIZE)

/* a row: its kind, and its first field (the fields follow it, each 0-terminated) */
enum { K_DAY, K_GAME };
static unsigned char kind[MAXROWS];
static char *rowp[MAXROWS];
static unsigned char ngames;

enum { P_T1, P_T2, P_WHEN, P_BLANK, P_COLS, P_ROW, P_SEC, P_TXT, P_MORE };
static unsigned char pkind[MAXPAGE];
static char *pagep[MAXPAGE];
static char *head;          /* HEAD's fields */
static unsigned char ncols;

static char *lgId[MAXLG], *lgName[MAXLG], *lgGames[MAXLG];
static unsigned char nlg;
static char leagueId[16], leagueName[24], updated[24], zone[8];
static char url[256];
static char row[100];
static unsigned char reading;   /* 1: a game's page is shown */

static void menuInfo(void);
static void menuRefresh(void);
static void menuScores(void);
static void menuQuit(void);
static void __fastcall__ menuLeague(unsigned char n);   /* GEOS passes the item in A */
static void __fastcall__ menuRegion(unsigned char n);   /* GEOS passes the item in A */
static void menuServer(void);

static struct menu geosMenu = {
    { 0, 0, 0, 0 }, 1 | VERTICAL,
    { { "Scores info", MENU_ACTION, menuInfo } }
};

static struct menu fileMenu = {
    { 0, 0, 0, 0 }, 3 | VERTICAL,
    {
        { "refresh", MENU_ACTION, menuRefresh },
        { "scores", MENU_ACTION, menuScores },
        { "quit", MENU_ACTION, menuQuit },
    }
};

/* the region's leagues in season, from the server */
static char lgLabel[MAXLG][24];
static struct menu leagueMenu = {
    { 0, 0, 0, 0 }, 1 | VERTICAL,
    {
        { lgLabel[0], MENU_ACTION, (void *)menuLeague }, { lgLabel[1], MENU_ACTION, (void *)menuLeague },
        { lgLabel[2], MENU_ACTION, (void *)menuLeague }, { lgLabel[3], MENU_ACTION, (void *)menuLeague },
        { lgLabel[4], MENU_ACTION, (void *)menuLeague }, { lgLabel[5], MENU_ACTION, (void *)menuLeague },
        { lgLabel[6], MENU_ACTION, (void *)menuLeague }, { lgLabel[7], MENU_ACTION, (void *)menuLeague },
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

static struct menu optionsMenu = {
    { 0, 0, 0, 0 }, 2 | VERTICAL,
    {
        { "region", SUB_MENU, &regionMenu },
        { "server...", MENU_ACTION, menuServer },
    }
};

static struct menu mainMenu = {
    { 0, UI_MENU_H - 1, 0, 0 }, 4 | HORIZONTAL,
    {
        { "geos", SUB_MENU, &geosMenu },
        { "file", SUB_MENU, &fileMenu },
        { "league", SUB_MENU, &leagueMenu },
        { "options", SUB_MENU, &optionsMenu },
    }
};

/* "*" in front of the current choice, as DeskTop marks its options */
static void labels(void)
{
    static const char *rn[4] = { "United States", "Canada", "United Kingdom", "Europe" };
    unsigned char i;

    for (i = 0; i < 4; ++i)
        sprintf(regionLabel[i], "%c%s", strcmp(prefs.region, regions[i]) ? ' ' : '*', rn[i]);
    for (i = 0; i < nlg; ++i)
        sprintf(lgLabel[i], "%c%.16s  %s", strcmp(leagueId, lgId[i]) ? ' ' : '*', lgName[i], lgGames[i]);
    if (!nlg)
        strcpy(lgLabel[0], " (none in season)");
    leagueMenu.number = (nlg ? nlg : 1) | VERTICAL;
    ui_menu_layout(&mainMenu);      /* the menus' sizes for their new items */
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

/* the k-th field after p (split's fields lie one after the other) */
static char *fld(char *p, unsigned char k)
{
    while (k--)
        p += strlen(p) + 1;
    return p;
}

static void bold(const char *s, unsigned char y, unsigned x)
{
    sprintf(row, CBOLDON "%.90s" CPLAINTEXT, s);
    ui_text(row, y, x);
}

/* right-aligned at x */
static void right(const char *s, unsigned char y, unsigned x)
{
    ui_text(s, y, x - ui_width(s));
}

static void rightBold(const char *s, unsigned char y, unsigned x)
{
    sprintf(row, CBOLDON "%.90s" CPLAINTEXT, s);
    ui_text(row, y, x - ui_width(row));
}

/* the scores: a day, or a game in columns: team, score, @/v/-, score, team, status */
static void gameRow(unsigned char n, unsigned char y, unsigned left, unsigned r)
{
    char *p = rowp[n];
    unsigned w;

    if (kind[n] == K_DAY) {
        bold(p, y, left);
        return;
    }
    p = fld(p, 1);
    ui_text_fit(p, y, left + 4, 30);                    /* team */
    right(fld(p, 1), y, left + 56);                     /* score */
    p = fld(p, 2);
    w = ui_width(p);
    ui_text(p, y, left + 64 - w / 2);                   /* @, v or - */
    p = fld(p, 1);
    ui_text(p, y, left + 72);                           /* score */
    ui_text_fit(fld(p, 1), y, left + 92, 30);           /* team */
    ui_text_fit(fld(p, 2), y, left + 132, r - left - 132);     /* status */
}

static const char *gameItem(unsigned char n)
{
    return rowp[n];
}

/* the game's page: the teams and score, the line score, sections of text */
static void pageRow(unsigned char n, unsigned char y, unsigned left, unsigned r)
{
    char *p = pagep[n];
    unsigned char i, c;
    unsigned x;

    (void)r;
    switch (pkind[n]) {
    case P_T1:
    case P_T2:
        c = pkind[n] == P_T1 ? 0 : 4;
        bold(fld(head, c), y, left + 4);
        rightBold(fld(head, c ? 3 : 1), y, left + 220);
        break;
    case P_WHEN:
        p = fld(head, 5);
        if (*p) {
            bold(p, y, left + 4);
            x = left + 12 + ui_width(p);
        } else
            x = left + 4;
        ui_text(fld(head, 6), y, x);
        break;
    case P_COLS:
    case P_ROW:
        ui_text_fit(p, y, left + 4, 36);
        for (i = 1, x = left + 40 + 18; i < ncols; ++i, x += 18) {
            p = fld(p, 1);
            if (i == ncols - 1 || pkind[n] == P_COLS)
                rightBold(p, y, x);
            else
                right(p, y, x);
        }
        break;
    case P_SEC:
        bold(p, y, left + 4);
        break;
    case P_TXT:
        ui_text(p, y, left + 4);
        break;
    case P_MORE:
        ui_text(p, y, left + 16);
        break;
    }
}

static const char *pageItem(unsigned char n)
{
    return pagep[n];
}

static void layout(void)
{
    listArea.top = win.top + 16;
    listArea.bot = win.bot - 14;
    listArea.left = win.left + 4;
    listArea.right = win.right - 4;
}

static void showScores(void)
{
    static char t[48];
    unsigned char i;
    reading = 0;
    sprintf(t, "Scores - %s", leagueName);
    ui_window(&win, leagueName[0] ? t : "Scores");
    for (i = 0; games.sel == 0xff && i < games.count; ++i)     /* the first game highlighted */
        if (kind[i] == K_GAME)
            games.sel = i;
    ui_list_draw(&games);
    if (updated[0]) {
        sprintf(row, "%u games, %s %s", ngames, updated, zone);
        ui_status(&win, row);
    }
}

static void showPage(void)
{
    reading = 1;
    ui_window(&win, leagueName);
    page.top = 0;
    ui_list_draw(&page);
    ui_status(&win, "Click or RETURN for the scores");
}

static void addPage(unsigned char k, char *p)
{
    if (page.count < MAXPAGE) {
        pkind[page.count] = k;
        pagep[page.count++] = p;
    }
}

/* a line of text in rows that fit, broken at spaces (in place: a break's space becomes the row's end) */
static void addText(char *s)
{
    unsigned avail = listArea.right - listArea.left - 11 - 8, w = 0;
    char *start = s, *space = 0, *p, *q;
    unsigned char more = 0;

    ui_use_font();
    ui_bold = 0;
    for (p = s; *p; ++p) {
        if (*p == ' ')
            space = p;
        w += ui_char_width(*p);
        if (w > avail && space) {
            *space = 0;
            addPage(more ? P_MORE : P_TXT, start);
            start = space + 1;
            space = 0;
            if (!more)
                avail -= 12;        /* the rows after the first are indented */
            more = 1;
            for (w = 0, q = start; q <= p; ++q)     /* the new row's width so far */
                w += ui_char_width(*q);
        }
    }
    addPage(more ? P_MORE : P_TXT, start);
}

static void loadGame(unsigned char n)
{
    static char *f[MAXCOLS + 1];
    char *p, *nl;
    unsigned char c;
    int got;

    if (kind[n] != K_GAME)
        return;
    ui_status(&win, "Getting the game...");
    sprintf(url, "%s/v1/game?league=%s&id=%s&%s", prefs.server, leagueId, rowp[n], prefs_query());
    got = http_get(url, gdata, FREE_RAM_SIZE - LISTSIZE);
    if (got < 0) {
        ui_net_error("Can't get the game.", prefs.server);
        showScores();
        return;
    }
    page.count = 0;
    page.sel = 0xff;
    head = 0;
    for (p = gdata; p && *p; p = nl) {
        nl = strchr(p, '\n');
        if (nl)
            *nl++ = 0;
        if (!strncmp(p, "HEAD|", 5)) {
            if (split(p, f, 8) == 8) {
                head = f[1];
                addPage(P_T1, head);
                addPage(P_T2, head);
                addPage(P_WHEN, head);
            }
        } else if (!strncmp(p, "COLS|", 5) || !strncmp(p, "ROW|", 4)) {
            c = split(p, f, MAXCOLS + 1) - 1;
            if (p[0] == 'C') {
                ncols = c;
                addPage(P_BLANK, "");
            }
            if (c == ncols)
                addPage(p[0] == 'C' ? P_COLS : P_ROW, f[1]);
        } else if (!strncmp(p, "SEC|", 4)) {
            addPage(P_BLANK, "");
            addPage(P_SEC, p + 4);
        } else if (!strncmp(p, "TXT|", 4)) {
            addText(p + 4);
        } else if (!strncmp(p, "ERR|", 4)) {
            ui_message("The server says:", p + 4);
        }
    }
    if (!head) {
        showScores();
        return;
    }
    showPage();
}

static void load(void)
{
    static char lgq[24];
    static char *f[9];
    char *p, *nl;
    int got;

    nlg = 0;
    ngames = 0;
    updated[0] = 0;
    games.count = 0;
    games.top = 0;
    games.sel = 0xff;
    ui_window(&win, "Scores");
    ui_status(&win, "Getting the scores...");
    url_encode(lgq, prefs.scores, sizeof(lgq));
    sprintf(url, "%s/v1/scores?league=%s&%s", prefs.server, lgq, prefs_query());
    got = http_get(url, data, LISTSIZE);
    if (got < 0) {
        ui_status(&win, "");
        ui_net_error("Can't get the scores.", prefs.server);
        labels();
        showScores();
        return;
    }
    for (p = data; p && *p; p = nl) {
        nl = strchr(p, '\n');
        if (nl)
            *nl++ = 0;      /* nl: the next line, or NULL after the last */
        if (!strncmp(p, "LG|", 3) && nlg < MAXLG) {
            if (split(p, f, 4) == 4) {
                lgId[nlg] = f[1];
                lgName[nlg] = f[2];
                lgGames[nlg++] = f[3];
            }
        } else if (!strncmp(p, "LEAGUE|", 7)) {
            if (split(p, f, 5) == 5) {
                strncpy(leagueId, f[1], sizeof(leagueId) - 1);
                strncpy(leagueName, f[2], sizeof(leagueName) - 1);
                strncpy(updated, f[3], sizeof(updated) - 1);
                strncpy(zone, f[4], sizeof(zone) - 1);
            }
        } else if (!strncmp(p, "DAY|", 4) && games.count < MAXROWS) {
            kind[games.count] = K_DAY;
            rowp[games.count++] = p + 4;
        } else if (!strncmp(p, "G|", 2) && games.count < MAXROWS) {
            if (split(p, f, 8) == 8) {
                kind[games.count] = K_GAME;
                rowp[games.count++] = f[1];     /* the game's id, then team, score, sep, score, team, status */
                ++ngames;
            }
        } else if (!strncmp(p, "ERR|", 4)) {
            ui_message("The server says:", p + 4);
        }
    }
    labels();
    showScores();
}

static void picked(unsigned char n)
{
    (void)n;
}

static void opened(unsigned char n)
{
    if (n != 0xff)
        loadGame(n);
}

/* ← and →: the league before or after this one in the menu */
static void nextLeague(signed char by)
{
    unsigned char i;
    if (nlg < 2)
        return;
    for (i = 0; i < nlg && strcmp(lgId[i], leagueId); ++i)
        ;
    i = (unsigned char)((i + nlg + by) % nlg);
    strncpy(prefs.scores, lgId[i], sizeof(prefs.scores) - 1);
    prefs_save();
    load();
}

static void otherPress(void)
{
    if (mouseData & 0x80)
        return;
    if (reading) {
        if (page.count > page.rows && mouseXPos > listArea.right - 11 && mouseYPos >= listArea.top
            && mouseYPos <= listArea.bot)
            ui_list_click(&page);       /* the scroll bar */
        else
            showScores();
        return;
    }
    ui_list_click(&games);
}

static void keyPress(void)
{
    if (reading) {
        if (keyData == CR || keyData == KEY_ESC || keyData == KEY_LARROW || keyData == ' ')
            showScores();
        else if (keyData == KEY_UP || keyData == '-')
            ui_list_scroll(&page, -1);
        else if (keyData == KEY_DOWN || keyData == '=')
            ui_list_scroll(&page, 1);
        return;
    }
    if (keyData == KEY_LEFT || keyData == '+')
        nextLeague(-1);
    else if (keyData == KEY_RIGHT || keyData == '*')
        nextLeague(1);
    else
        ui_list_key(&games, keyData);
}

static void menuInfo(void)
{
    GotoFirstMenu();
    ui_about("Scores " VERSION, "Data: ESPN, through FujiNet");
}

static void menuRefresh(void)
{
    GotoFirstMenu();
    load();
}

static void menuScores(void)
{
    GotoFirstMenu();
    showScores();
}

static void menuQuit(void)
{
    EnterDeskTop();
}

static void __fastcall__ menuLeague(unsigned char n)
{
    GotoFirstMenu();
    if (n < nlg) {
        strncpy(prefs.scores, lgId[n], sizeof(prefs.scores) - 1);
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
        ui_error("Scores talks to FujiNet through");
        EnterDeskTop();
    }
    layout();
    ui_list_init(&games, &listArea);
    games.item = gameItem;
    games.draw = gameRow;
    games.picked = picked;
    games.opened = opened;
    ui_list_init(&page, &listArea);
    page.item = pageItem;
    page.draw = pageRow;
    otherPressVec = otherPress;
    keyVector = keyPress;
    load();
    MainLoop();
}
