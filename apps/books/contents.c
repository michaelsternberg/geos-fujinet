/*
 * FujiNet Books, record 7 (books.h): the book's contents, its chapters (a story without them: its numbered
 * sections) and the page each starts on
 *
 *   GET <server>/v1/books/toc?id=<id>&w=300&lines=13
 *       TOC|<places>|<pages>, then CH|<page>|<title> each, in order (the pages of the reading screen's layout)
 *
 * The chapter being read is picked as it opens. J, RETURN, a double click or "Jump to chapter": its first page; G
 * or "Go to page": a page or a percent asked for (askpage.h); B, ESC or "Back": the page that was being read.
 */

#include <geos.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "fujinet.h"
#include "ui.h"
#include "books.h"
#include "askpage.h"

#define TOC_MAX 100
#define BAR_TOP (194 - 12)  /* the buttons and the place: win.bot - 12 */
#define BTN_N 3

static struct window listArea = { 33, BAR_TOP - 3, 8, 311 };
static ui_list list;
static unsigned char n;
static char *title[TOC_MAX];
static unsigned at[TOC_MAX];
static char *f[3];
static const char *const btn[BTN_N] = {     /* (the key's letter underlined) */
    CULINEON "J" CULINEOFF "ump to chapter", CULINEON "G" CULINEOFF "o to page", CULINEON "B" CULINEOFF "ack"
};
static unsigned btnX[BTN_N + 1];

static void drawRow(unsigned char i, unsigned char y, unsigned left, unsigned right)
{
    sprintf(row, "%u", at[i]);
    ui_text(row, y, right - ui_width(row));
    ui_text_fit(title[i], y, left, right - left - 40);
}

static void buttons(void)
{
    unsigned x = win.left + 6, w;
    unsigned char i;

    SetPattern(0);
    ui_rect(BAR_TOP, win.bot - 1, win.left + 1, win.right - 1);
    Rectangle();
    for (i = 0; i < BTN_N; ++i) {
        w = ui_width(btn[i]) + 12;
        btnX[i] = x;
        ui_rect(BAR_TOP, win.bot - 2, x, x + w);
        FrameRectangle(0xff);
        ui_text(btn[i], win.bot - 5, x + 6);
        x += w + 6;
    }
    btnX[BTN_N] = x;
    sprintf(row, "Page %u of %u", page, pages);
    ui_text(row, win.bot - 5, win.right - 4 - ui_width(row));
}

static void goThere(unsigned p)
{
    if (p) {
        jumpTo = p;
        want = SCR_PAGE;
    }
}

static void opened(unsigned char i)
{
    if (i < n)
        goThere(at[i]);
}

/* G and the book menu's "go to page" */
void contents_goto(void)
{
    goThere(ask_page());
}

static void action(unsigned char b)
{
    if (b == 0)
        opened(list.sel);
    else if (b == 1)
        contents_goto();
    else
        want = SCR_PAGE;
}

static unsigned char key(char k)
{
    if (ui_list_key(&list, k))
        return 1;
    if (k == 'j' || k == 'J')
        opened(list.sel);
    else if (k == 'g' || k == 'G')
        contents_goto();
    else if (k == 'b' || k == 'B' || UI_KEY_BACK(k))
        want = SCR_PAGE;
    else
        return 0;
    return 1;
}

static unsigned char click(void)
{
    unsigned char i;
    if (mouseYPos >= BAR_TOP) {
        for (i = 0; i < BTN_N; ++i)
            if (mouseXPos >= btnX[i] && mouseXPos < btnX[i + 1] - 6) {
                action(i);
                return 1;
            }
        return 0;
    }
    return ui_list_click(&list);
}

static unsigned char fetch(void)
{
    char *p, *nl;

    n = 0;
    sprintf(url, "%s/v1/books/toc?id=%u&w=%u&lines=%u&font=%s", server, bookId, TEXT_W, LINES, fontArg);
    if (http_get(url, BUF, BUF_SIZE) < 0) {
        ui_status(&win, "");
        ui_net_error("Can't get the contents.", server);
        return 0;
    }
    for (p = BUF; p && *p; p = nl) {
        nl = strchr(p, '\n');
        if (nl)
            *nl++ = 0;
        if (!strncmp(p, "CH|", 3) && n < TOC_MAX && split(p, f, 3) == 3) {
            at[n] = atoi(f[1]);
            title[n++] = f[2];
        } else if (!strncmp(p, "ERR|", 4)) {
            ui_message("The server says:", p + 4);
        }
    }
    return 1;
}

void contents_open(void)
{
    unsigned char i;

    screenKey = key;
    screenClick = click;
    listOk = 0;                             /* (BUF is the contents') */
    SetPattern(2);
    ui_rect(UI_MENU_H + 1, 199, 0, 319);
    Rectangle();
    ui_window(&win, "Contents");
    ui_status(&win, "Getting the contents...");
    if (!fetch()) {
        want = SCR_PAGE;
        return;
    }
    ui_list_init(&list, &listArea);
    list.draw = drawRow;
    list.picked = 0;                        /* (ui_list_init leaves them: this record's data is what the last
                                               record left there) */
    list.opened = opened;
    list.count = n;
    list.sel = 0xff;
    for (i = 0; i < n; ++i)                 /* the chapter being read */
        if (at[i] <= page)
            list.sel = i;
    if (list.sel == 0xff && n)              /* (before the first chapter: the first) */
        list.sel = 0;
    if (list.sel != 0xff && list.sel >= list.rows)
        list.top = list.sel - list.rows / 2;
    if (list.top + list.rows > n)
        list.top = n > list.rows ? n - list.rows : 0;
    ui_list_draw(&list);
    buttons();
}
