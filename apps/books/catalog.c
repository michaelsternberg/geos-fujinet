/*
 * FujiNet Books, record 1 (books.h): the shelf's works, a list, and under it the one picked's details
 *
 *   GET <server>/v1/books/list?from=0&n=12&w=300&lines=4
 *       LIST|<works>, then each: BOOK|id|title|author|year|minutes|source|cover, S|x|synopsis line (up to 4,
 *       laid out by the server in the reading font: drawn as they come)
 *
 * The list is the system font's (titles, authors and sources in ASCII), the synopsis the reading font's. Moving
 * the highlight shows its details at once: they all came with the list.
 */

#include <geos.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "fujinet.h"
#include "ui.h"
#include "prefs.h"
#include "books.h"

#define MAXBOOKS 12
#define SYN_LINES 4
#define SYN_W 300
#define DETAIL_TOP 104
#define SYN_Y 138           /* the synopsis' first baseline */
#define SYN_STEP 12

static struct window listArea = { 33, 102, 8, 311 };
static ui_list list;
static unsigned char nbooks;
static char *id[MAXBOOKS], *title[MAXBOOKS], *author[MAXBOOKS], *year[MAXBOOKS], *mins[MAXBOOKS],
            *source[MAXBOOKS];
static char *syn[MAXBOOKS][SYN_LINES];  /* "x|text" */
static char *f[8];

static const char *item(unsigned char n)
{
    return title[n];
}

static void details(unsigned char n)
{
    unsigned char i;
    char *t;

    SetPattern(0);
    ui_rect(DETAIL_TOP, win.bot - 12, win.left + 1, win.right - 1);
    Rectangle();
    ui_rect(DETAIL_TOP, DETAIL_TOP, win.left + 4, win.right - 4);
    FrameRectangle(0xff);
    if (n >= nbooks)
        return;
    PutString(CBOLDON, 0, 0);
    ui_text_fit(title[n], DETAIL_TOP + 10, TEXT_X, SYN_W);
    PutString(CPLAINTEXT, 0, 0);
    strcpy(row, author[n]);
    if (*year[n])
        sprintf(row + strlen(row), ", %s", year[n]);
    sprintf(row + strlen(row), "  -  %s min", mins[n]);
    if (*source[n])
        sprintf(row + strlen(row), "  -  %s", source[n]);
    ui_text_fit(row, DETAIL_TOP + 21, TEXT_X, SYN_W);
    book_font();
    for (i = 0; i < SYN_LINES && syn[n][i]; ++i) {
        t = strchr(syn[n][i], '|');
        PutString(t ? t + 1 : syn[n][i], SYN_Y + i * SYN_STEP, TEXT_X + atoi(syn[n][i]));
    }
    UseSystemFont();
}

static void picked(unsigned char n)
{
    if (n != 0xff) {
        pick = n;
        details(n);
    }
}

static void opened(unsigned char n)
{
    if (n == 0xff || n >= nbooks)
        return;
    pick = n;
    bookId = atoi(id[n]);
    strncpy(bookTitle, title[n], sizeof(bookTitle) - 1);
    bookTitle[sizeof(bookTitle) - 1] = 0;
    page = 0;               /* the first page, the server's numbers coming with it */
    want = SCR_PAGE;
}

static void fetch(void)
{
    char *p, *nl;
    int got;
    unsigned char s = 0;

    nbooks = 0;
    sprintf(url, "%s/v1/books/list?from=0&n=%u&w=%u&lines=%u", prefs.server, MAXBOOKS, SYN_W, SYN_LINES);
    got = http_get(url, BUF, BUF_SIZE);
    if (got < 0) {
        ui_status(&win, "");
        ui_net_error("Can't get the shelf.", prefs.server);
        return;
    }
    memset(syn, 0, sizeof(syn));
    for (p = BUF; p && *p; p = nl) {
        nl = strchr(p, '\n');
        if (nl)
            *nl++ = 0;
        if (!strncmp(p, "BOOK|", 5) && nbooks < MAXBOOKS) {
            if (split(p, f, 8) >= 7) {
                id[nbooks] = f[1];
                title[nbooks] = f[2];
                author[nbooks] = f[3];
                year[nbooks] = f[4];
                mins[nbooks] = f[5];
                source[nbooks++] = f[6];
                s = 0;
            }
        } else if (!strncmp(p, "S|", 2) && nbooks && s < SYN_LINES) {
            syn[nbooks - 1][s++] = p + 2;
        } else if (!strncmp(p, "ERR|", 4)) {
            ui_message("The server says:", p + 4);
        }
    }
}

static unsigned char key(char k)
{
    unsigned char used = ui_list_key(&list, k);
    if (used && list.sel != 0xff && list.sel != pick) {
        pick = list.sel;
        details(pick);
    }
    return used;
}

static unsigned char click(void)
{
    return ui_list_click(&list);
}

void catalog_open(void)
{
    screenKey = key;
    screenClick = click;
    /* the page screen whitened everything under the menu: give back the desktop's pattern */
    SetPattern(2);
    ui_rect(UI_MENU_H + 1, 199, 0, 319);
    Rectangle();
    ui_window(&win, "FujiNet Books");
    ui_status(&win, "Getting the shelf...");
    fetch();
    ui_list_init(&list, &listArea);
    list.item = item;
    list.picked = picked;
    list.opened = opened;
    list.count = nbooks;
    list.sel = nbooks ? (pick < nbooks ? pick : 0) : 0xff;
    if (list.sel != 0xff && list.sel >= list.rows)
        list.top = list.sel - list.rows + 1;
    ui_list_draw(&list);
    if (nbooks)
        details(list.sel);
    ui_status(&win, nbooks ? "RETURN or a double click: read.  Arrows: choose" : "The shelf is empty");
}
