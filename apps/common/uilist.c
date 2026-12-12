/*
 * FujiNet for GEOS: the list (see ui.h), apart from ui.c so that a program without one doesn't carry it
 */

#include <geos.h>
#include "ui.h"

#define rect ui_rect

/* list */

void ui_list_init(ui_list *l, struct window *area)
{
    l->area = *area;
    l->rows = (area->bot - area->top + 1) / UI_LINE;
    l->count = 0;
    l->top = 0;
    l->sel = 0xff;
    l->draw = 0;
}

static unsigned textRight(ui_list *l);

static void row_rect(ui_list *l, unsigned char row)
{
    rect(l->area.top + row * UI_LINE, l->area.top + row * UI_LINE + UI_LINE - 1, l->area.left, textRight(l));
}

#define BAR_W 11     /* the scroll bar at the right, when the items don't fit */

static unsigned textRight(ui_list *l)
{
    return l->count > l->rows ? l->area.right - BAR_W : l->area.right;
}

static void arrow(unsigned char y, unsigned x, signed char dir)
{
    /* a small triangle, 7 wide and 4 high, pointing up (dir -1) or down (1) */
    unsigned char k;
    for (k = 0; k < 4; ++k)
        HorizontalLine(0xff, dir < 0 ? y + k : y + 3 - k, x + 3 - k, x + 3 + k);
}

static void drawBar(ui_list *l)
{
    unsigned x = l->area.right - BAR_W + 1;
    unsigned char h, pos, len;

    SetPattern(0);
    rect(l->area.top, l->area.bot, x, l->area.right);
    Rectangle();
    VerticalLine(0xff, l->area.top, l->area.bot, x);
    HorizontalLine(0xff, l->area.top + 9, x, l->area.right);
    HorizontalLine(0xff, l->area.bot - 9, x, l->area.right);
    arrow(l->area.top + 3, x + 2, -1);
    arrow(l->area.bot - 6, x + 2, 1);
    /* the thumb: where the shown rows are among all items */
    h = l->area.bot - l->area.top - 20;
    len = (unsigned)h * l->rows / l->count;
    if (len < 4)
        len = 4;
    pos = l->top >= l->count - l->rows ? h - len : (unsigned)(h - len) * l->top / (l->count - l->rows);
    SetPattern(2);
    rect(l->area.top + 11 + pos, l->area.top + 9 + pos + len, x + 2, l->area.right - 1);
    Rectangle();
}

void ui_list_draw(ui_list *l)
{
    unsigned char i, n;
    unsigned right = textRight(l);

    SetPattern(0);
    rect(l->area.top, l->area.bot, l->area.left, right);
    Rectangle();
    for (i = 0; i < l->rows; ++i) {
        n = l->top + i;
        if (n >= l->count)
            break;
        if (l->draw)
            l->draw(n, l->area.top + i * UI_LINE + 7, l->area.left + 2, right - 2);
        else
            ui_text_fit(l->item(n), l->area.top + i * UI_LINE + 7, l->area.left + 2, right - l->area.left - 4);
        if (n == l->sel) {
            rect(l->area.top + i * UI_LINE, l->area.top + i * UI_LINE + UI_LINE - 1, l->area.left, right);
            InvertRectangle();
        }
    }
    if (l->count > l->rows)
        drawBar(l);
}

void ui_list_scroll(ui_list *l, signed char by)
{
    int t = (int)l->top + by;
    if (t > (int)l->count - (int)l->rows)
        t = (int)l->count - (int)l->rows;
    if (t < 0)
        t = 0;
    if ((unsigned char)t != l->top && (by < 0 || (unsigned char)t > l->top)) {  /* (only the way asked: the last
                                                   page, part of it empty, no further) */
        l->top = (unsigned char)t;
        ui_list_draw(l);
    }
}

/* n selected; one off the rows shown turns the page: the next one starts with it, the one before ends with it (the
   last page's rows below the list's end empty), so the list is drawn again once a page, not at every row */
static void select(ui_list *l, unsigned char n)
{
    unsigned char t = l->top;

    if (l->sel != 0xff && (unsigned char)(l->sel - t) < l->rows) {
        row_rect(l, l->sel - t);
        InvertRectangle();
    }
    l->sel = n;
    if (n != 0xff) {
        if ((unsigned char)(n - t) < l->rows) {
            row_rect(l, n - t);
            InvertRectangle();
        } else {
            l->top = n > t ? n : (n >= l->rows ? n - l->rows + 1 : 0);
            ui_list_draw(l);                    /* (the selection inverted in it) */
        }
    }
    if (l->picked)
        l->picked(n);
}

unsigned char ui_list_click(ui_list *l)
{
    unsigned char row, n;

    if (mouseYPos < l->area.top || mouseYPos > l->area.bot || mouseXPos < l->area.left || mouseXPos > l->area.right)
        return 0;
    if (mouseXPos > textRight(l)) {
        /* scroll bar: arrows a row, above or below them a page */
        if (mouseYPos < l->area.top + 10)
            ui_list_scroll(l, -1);
        else if (mouseYPos > l->area.bot - 10)
            ui_list_scroll(l, 1);
        else if (mouseYPos < (l->area.top + l->area.bot) / 2)
            ui_list_scroll(l, -(signed char)(l->rows - 1));
        else
            ui_list_scroll(l, l->rows - 1);
        return 1;
    }
    row = (mouseYPos - l->area.top) / UI_LINE;
    n = l->top + row;
    if (n >= l->count)
        n = 0xff;
    if (n != 0xff && n == l->sel && dblClickCount) {
        if (l->opened)
            l->opened(n);
        return 1;
    }
    select(l, n);
    dblClickCount = 30;     /* a second click within half a second opens */
    return 1;
}

unsigned char ui_list_key(ui_list *l, char key)
{
    if (!l->count)
        return 0;
    if (key == '-')                     /* (CTRL makes them the arrows: without it too) */
        key = KEY_UP;
    else if (key == '=')
        key = KEY_DOWN;
    switch (key) {
    case KEY_UP:
        select(l, l->sel == 0xff || l->sel == 0 ? 0 : l->sel - 1);
        return 1;
    case KEY_DOWN:
        select(l, l->sel == 0xff ? 0 : (l->sel + 1 < l->count ? l->sel + 1 : l->sel));
        return 1;
    case CR:
        if (l->sel != 0xff && l->opened)
            l->opened(l->sel);
        return 1;
    }
    return 0;
}
