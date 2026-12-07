/*
 * FujiNet for GEOS: shared screen pieces (see ui.h): GEOS's drawing window, a checkbox, the text's font and widths,
 * messages, menus. A window (its background, frame and title, its text and status line) and the text dialog are
 * uiwin.c's: a program that hasn't got one doesn't link them, and the FujiNet Terminal has them in one record of its
 * own (record 1, not in its resident part).
 */

#include <geos.h>
#include <string.h>
#include <stdlib.h>
#include "ui.h"
#include "fujinet.h"


static struct window r;
unsigned ui_width(const char *s);
#define rect ui_rect

void ui_rect(unsigned char top, unsigned char bot, unsigned left, unsigned right)
{
    r.top = top;
    r.bot = bot;
    r.left = left;
    r.right = right;
    InitDrawWindow(&r);
}

void ui_checkbox(unsigned char y, unsigned x, unsigned char on)
{
    rect(y, y + 6, x, x + 6);
    SetPattern(0);
    Rectangle();
    FrameRectangle(0xff);
    if (on) {
        rect(y + 2, y + 4, x + 2, x + 4);
        SetPattern(1);
        Rectangle();
    }
}

/* the font for text: the system font, or one an app gives (its ASCII the same, more characters from 128) */
static struct fontdesc *textFont;

void ui_font(struct fontdesc *font)
{
    textFont = font;
}

/* before text is measured or drawn: GEOS sets the system font again for its menus and dialog boxes */
void ui_use_font(void)
{
    if (textFont)
        LoadCharSet(textFont);
    else
        UseSystemFont();
}

/* width of a character in the system font, bold one pixel wider; style codes have none */
unsigned char ui_bold;

unsigned char ui_char_width(char c)
{
    if ((unsigned char)c < 32) {
        if (c == BOLDON)
            ui_bold = 1;
        else if (c == PLAINTEXT)
            ui_bold = 0;
        return 0;
    }
    return GetCharWidth(c) + ui_bold;
}

static char errline[40];

const char *ui_fn_reason(void)
{
    switch (fn_error) {
    case FN_NODRIVER:
        strcpy(errline, "Needs GEOS's FujiNet edition.");
        break;
    case FN_TIMEOUT:
        strcpy(errline, "FujiNet doesn't answer.");
        break;
    case FN_NAK:
        strcpy(errline, "FujiNet refused the command.");
        break;
    default:
        strcpy(errline, "FujiNet error ");      /* (not sprintf: a program needn't carry printf for this) */
        utoa(fn_error, errline + 14, 10);
        strcat(errline, ".");
    }
    return errline;
}

void ui_error(const char *what)
{
    DlgBoxOk((char *)what, (char *)ui_fn_reason());
}

void ui_message(const char *l1, const char *l2)
{
    DlgBoxOk((char *)l1, (char *)l2);
}

void ui_about(const char *name, const char *l2)
{
    static char l1[40];
    strcpy(l1, CBOLDON);
    strcat(l1, name);
    strcat(l1, CPLAINTEXT);
    DlgBoxOk(l1, (char *)l2);
}

/* menus */

unsigned ui_width(const char *s)
{
    unsigned w = 0;
    ui_use_font();
    ui_bold = 0;
    for (; *s; ++s)
        w += ui_char_width(*s);
    return w;
}

void ui_menu_fit(struct menu *m)
{
    unsigned char i, n = m->number & 0x1f;
    unsigned w, max = 0, x;
    struct menu *sub;

    x = m->size.left;
    for (i = 0; i < n; ++i) {
        w = ui_width(m->items[i].name);
        x += w + 8;
        if (w > max)
            max = w;
    }
    if (m->number & VERTICAL) {
        m->size.right = m->size.left + max + 8;
        m->size.bot = m->size.top + n * 14 + 1;
    } else {
        m->size.right = x;
    }
    /* its submenus: below their item in a menu bar, to the right of it in a vertical menu; on the screen */
    x = m->size.left;
    for (i = 0; i < n; ++i) {
        if (m->items[i].type == SUB_MENU) {
            sub = (struct menu *)m->items[i].rest;
            if (m->number & VERTICAL) {
                sub->size.left = m->size.right + 1;     /* (not on its parent's edge: GEOS put back a
                                                           shared column wrongly when the menus closed) */
                sub->size.top = m->size.top + i * 14;
            } else {
                sub->size.left = x;
                sub->size.top = m->size.bot;
            }
            ui_menu_fit(sub);
            if (sub->size.right > SC_PIX_WIDTH - 1) {
                w = sub->size.right - sub->size.left;
                sub->size.right = SC_PIX_WIDTH - 1;
                sub->size.left = SC_PIX_WIDTH - 1 - w;
            }
        }
        x += ui_width(m->items[i].name) + 8;
    }
}

void ui_menu_layout(struct menu *main)
{
    UseSystemFont();
    ui_menu_fit(main);
}

void ui_menu(struct menu *main)
{
    ui_menu_layout(main);
    DoMenu(main);
}
