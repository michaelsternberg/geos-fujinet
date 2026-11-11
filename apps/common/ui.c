/*
 * FujiNet for GEOS: shared screen pieces (see ui.h)
 */

#include <geos.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include "ui.h"
#include "fujinet.h"

#define BG_PATTERN 2    /* DeskTop's background */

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

void ui_background(void)
{
    SetPattern(BG_PATTERN);
    rect(UI_MENU_H + 1, 199, 0, 319);
    Rectangle();
}

void ui_clear(struct window *w)
{
    SetPattern(0);
    rect(w->top + 13, w->bot - 1, w->left + 1, w->right - 1);
    Rectangle();
}

unsigned char ui_window(struct window *w, const char *title)
{
    unsigned width;

    SetPattern(0);
    rect(w->top, w->bot, w->left, w->right);
    Rectangle();
    FrameRectangle(0xff);
    /* title bar: horizontal lines as DeskTop's windows, the title on white */
    SetPattern(9);
    rect(w->top + 2, w->top + 10, w->left + 2, w->right - 2);
    Rectangle();
    rect(w->top + 12, w->top + 12, w->left, w->right);
    FrameRectangle(0xff);
    width = ui_width(title) + strlen(title) + 16;     /* bold: a pixel more per character */
    SetPattern(0);
    rect(w->top + 2, w->top + 10, (w->left + w->right - width) / 2, (w->left + w->right + width) / 2);
    Rectangle();
    PutString(CBOLDON, 0, 0);
    ui_text(title, w->top + 9, (w->left + w->right - width) / 2 + 8);
    PutString(CPLAINTEXT, 0, 0);
    return w->top + 13 + 9;
}

/* the font for text: the system font, or one an app gives (its ASCII the same, more characters from 128) */
static struct fontdesc *textFont;

void ui_font(struct fontdesc *font)
{
    textFont = font;
}

/* before text is measured or drawn: GEOS sets the system font again for its menus and dialog boxes */
static void useFont(void)
{
    if (textFont)
        LoadCharSet(textFont);
    else
        UseSystemFont();
}

void ui_text(const char *s, unsigned char y, unsigned x)
{
    useFont();
    PutString((char *)s, y, x);
}

/* width of a character in the system font, bold one pixel wider; style codes have none */
static unsigned char bold;

static unsigned char charWidth(char c)
{
    if ((unsigned char)c < 32) {
        if (c == BOLDON)
            bold = 1;
        else if (c == PLAINTEXT)
            bold = 0;
        return 0;
    }
    return GetCharWidth(c) + bold;
}

void ui_text_fit(const char *s, unsigned char y, unsigned x, unsigned width)
{
    static char buf[81];
    unsigned w = 0, dots;
    unsigned char n = 0;

    useFont();
    bold = 0;
    while (s[n] && n < 76) {
        w += charWidth(s[n]);
        if (w > width)
            break;
        buf[n] = s[n];
        ++n;
    }
    if (s[n] && n < 76) {
        /* cut: make room for the dots */
        dots = 3 * charWidth('.');
        while (n && w + dots > width) {
            --n;
            w -= charWidth(s[n]);
        }
        buf[n++] = '.';
        buf[n++] = '.';
        buf[n++] = '.';
    }
    buf[n++] = PLAINTEXT;
    buf[n] = 0;
    PutString(buf, y, x);
}

unsigned char ui_wrap(const char *s, unsigned char y, unsigned x, unsigned width, unsigned char step,
                      unsigned char maxlines)
{
    static char line[81];
    unsigned char lines = 0, n, lastSpace;
    unsigned w;

    useFont();
    bold = 0;
    while (*s && lines < maxlines) {
        while (*s == ' ')
            ++s;
        n = 0;
        w = 0;
        lastSpace = 0;
        while (s[n] && n < 80) {
            w += charWidth(s[n]);
            if (w > width)
                break;
            if (s[n] == ' ')
                lastSpace = n;
            ++n;
        }
        if (s[n] && n < 80 && lastSpace)
            n = lastSpace;         /* break at the last space that fits */
        if (lines + 1 == maxlines && s[n]) {
            ui_text_fit(s, y, x, width);    /* the last line: cut with "..." */
            return lines + 1;
        }
        memcpy(line, s, n);
        line[n] = 0;
        PutString(line, y, x);
        s += n;
        y += step;
        ++lines;
    }
    PutString(CPLAINTEXT, 0, 0);
    return lines;
}

void ui_status(struct window *w, const char *s)
{
    unsigned width = 0;
    const char *p;

    SetPattern(0);
    rect(w->bot - 11, w->bot - 1, w->left + 1, w->right - 1);
    Rectangle();
    useFont();
    for (p = s; *p; ++p)
        width += GetCharWidth(*p);
    PutString((char *)s, w->bot - 3, (w->left + w->right - width) / 2);
}

static char errline[40];

void ui_error(const char *what)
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
    DlgBoxOk((char *)what, errline);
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

unsigned char ui_ask(const char *prompt, char *buf, unsigned char len)
{
    return DlgBoxGetString(buf, len, (char *)prompt, "") != CANCEL;
}

/* menus */

unsigned ui_width(const char *s)
{
    unsigned w = 0;
    useFont();
    bold = 0;
    for (; *s; ++s)
        w += charWidth(*s);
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
                sub->size.left = m->size.right;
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
