/*
 * FujiNet for GEOS: a window (see ui.h): the background around it, its frame and title, text in it (cut to fit), its
 * status line; and a dialog asking for text. (A module of its own: the FujiNet Terminal compiles it into record 1.)
 */

#include <geos.h>
#include <string.h>
#include "ui.h"

#define BG_PATTERN 2    /* DeskTop's background */

void ui_background(void)
{
    SetPattern(BG_PATTERN);
    ui_rect(UI_MENU_H + 1, 199, 0, 319);
    Rectangle();
}

void ui_clear(struct window *w)
{
    SetPattern(0);
    ui_rect(w->top + 13, w->bot - 1, w->left + 1, w->right - 1);
    Rectangle();
}

unsigned char ui_window(struct window *w, const char *title)
{
    unsigned width;

    SetPattern(0);
    ui_rect(w->top, w->bot, w->left, w->right);
    Rectangle();
    FrameRectangle(0xff);
    /* title bar: horizontal lines as DeskTop's windows, the title on white */
    SetPattern(9);
    ui_rect(w->top + 2, w->top + 10, w->left + 2, w->right - 2);
    Rectangle();
    ui_rect(w->top + 12, w->top + 12, w->left, w->right);
    FrameRectangle(0xff);
    width = ui_width(title) + strlen(title) + 16;     /* bold: a pixel more per character */
    SetPattern(0);
    ui_rect(w->top + 2, w->top + 10, (w->left + w->right - width) / 2, (w->left + w->right + width) / 2);
    Rectangle();
    PutString(CBOLDON, 0, 0);
    ui_text(title, w->top + 9, (w->left + w->right - width) / 2 + 8);
    PutString(CPLAINTEXT, 0, 0);
    return w->top + 13 + 9;
}

void ui_text(const char *s, unsigned char y, unsigned x)
{
    ui_use_font();
    PutString((char *)s, y, x);
}

void ui_text_fit(const char *s, unsigned char y, unsigned x, unsigned width)
{
    static char buf[81];
    unsigned w = 0, dots;
    unsigned char n = 0;

    ui_use_font();
    ui_bold = 0;
    while (s[n] && n < 76) {
        w += ui_char_width(s[n]);
        if (w > width)
            break;
        buf[n] = s[n];
        ++n;
    }
    if (s[n] && n < 76) {
        /* cut: make room for the dots */
        dots = 3 * ui_char_width('.');
        while (n && w + dots > width) {
            --n;
            w -= ui_char_width(s[n]);
        }
        buf[n++] = '.';
        buf[n++] = '.';
        buf[n++] = '.';
    }
    buf[n++] = PLAINTEXT;
    buf[n] = 0;
    PutString(buf, y, x);
}

void ui_status(struct window *w, const char *s)
{
    unsigned width = 0;
    const char *p;

    SetPattern(0);
    ui_rect(w->bot - 11, w->bot - 1, w->left + 1, w->right - 1);
    Rectangle();
    ui_use_font();
    for (p = s; *p; ++p)
        width += GetCharWidth(*p);
    PutString((char *)s, w->bot - 3, (w->left + w->right - width) / 2);
}

unsigned char ui_ask(const char *prompt, char *buf, unsigned char len)
{
    return DlgBoxGetString(buf, len, (char *)prompt, "") != CANCEL;
}
