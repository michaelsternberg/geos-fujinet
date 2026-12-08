/*
 * FujiNet for GEOS: a page's scroll bar (see ui.h; the Reader's post.c, record 3, where the list isn't),
 * drawn as the list's (uilist.c, which keeps its own: the programs with only a list are as they were)
 */

#include <geos.h>
#include "ui.h"

#define rect ui_rect
#define BAR_W 11

static void arrow(unsigned char y, unsigned x, signed char dir)
{
    /* a small triangle, 7 wide and 4 high, pointing up (dir -1) or down (1) */
    unsigned char k;
    for (k = 0; k < 4; ++k)
        HorizontalLine(0xff, dir < 0 ? y + k : y + 3 - k, x + 3 - k, x + 3 + k);
}

void ui_scrollbar(const struct window *a, unsigned shown, unsigned total, unsigned at)
{
    /* statics, the area's edges read once: cc65's code through a pointer is far bigger */
    static unsigned char t, b, h, pos, len;
    static unsigned x, r;

    t = a->top;
    b = a->bot;
    r = a->right;
    x = r - BAR_W + 1;
    SetPattern(0);
    rect(t, b, x, r);
    Rectangle();
    VerticalLine(0xff, t, b, x);
    HorizontalLine(0xff, t + 9, x, r);
    HorizontalLine(0xff, b - 9, x, r);
    arrow(t + 3, x + 2, -1);
    arrow(b - 6, x + 2, 1);
    /* the thumb: where the shown part is in the whole (in steps that keep the products in 16 bits) */
    while (total > 255) {
        total >>= 1;
        shown >>= 1;
        at >>= 1;
    }
    h = b - t - 20;
    len = (unsigned)h * (shown | 1) / total;
    if (len < 4)
        len = 4;
    pos = total > shown ? (unsigned)(h - len) * at / (total - shown) : 0;
    if (pos > h - len)
        pos = h - len;
    SetPattern(2);
    rect(t + 11 + pos, t + 9 + pos + len, x + 2, r - 1);
    Rectangle();
}
