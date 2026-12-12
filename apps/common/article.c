/*
 * FujiNet for GEOS: a story's page with its picture (see article.h). One page, its state in statics: cc65's code
 * for them is far smaller than through a pointer.
 */

#include <geos.h>
#include <string.h>
#include <stdio.h>
#include "article.h"
#include "fujinet.h"
#include "prefs.h"
#include "ui.h"

#pragma static-locals(on)

#define STEP 11             /* a text line */
#define KEY_STEP (4 * STEP) /* a cursor key scrolls 4 lines (the scroll bar's arrows one) */
#define BAR_W 11            /* the scroll bar, as the list's (uilist.c) */
#define BUTTON_H 16         /* the "Show picture" button, or a line about the picture */
#define BUTTON_W 104
#define TITLE_Y 10          /* the headline's first baseline, from the page's top */
#define MAXTEXT 24          /* lines of text at most */

enum { PIC_NONE, PIC_BUTTON, PIC_SHOWN, PIC_MSG };

ui_article ui_page;
#define P ui_page

static unsigned off;        /* pixels scrolled down */
static unsigned height;     /* the page's */
static unsigned most;       /* the most it scrolls */
static unsigned char top, bot, viewH;
static unsigned left, right, textX, textW;      /* (x: 0-319) */
static unsigned char titleLines, textLines, state, cards, picH, whenY, textY;
static unsigned picY;       /* the picture's top, from the page's top */
static char *picData;
static const char *msg;     /* PIC_MSG's line */
static char err[40];
static char url[128];
static struct iconpic pic;

static void arrow(unsigned char y, unsigned x, signed char dir)
{
    unsigned char k;
    for (k = 0; k < 4; ++k)
        HorizontalLine(0xff, dir < 0 ? y + k : y + 3 - k, x + 3 - k, x + 3 + k);
}

static void box(unsigned char t, unsigned char b, unsigned l, unsigned r, unsigned char pattern)
{
    SetPattern(pattern);
    ui_rect(t, b, l, r);
    Rectangle();
}

static void drawBar(void)
{
    unsigned x = right - BAR_W + 1;
    unsigned char h, pos, len;

    box(top, bot, x, right, 0);
    if (!most)
        return;
    VerticalLine(0xff, top, bot, x);
    HorizontalLine(0xff, top + 9, x, right);
    HorizontalLine(0xff, bot - 9, x, right);
    arrow(top + 3, x + 2, -1);
    arrow(bot - 6, x + 2, 1);
    h = bot - top - 20;
    len = h * viewH / height;
    if (len < 4)
        len = 4;
    pos = (h - len) * (off >> 2) / ((most >> 2) | 1);
    if (pos > h - len)
        pos = h - len;
    box(top + 11 + pos, top + 9 + pos + len, x + 2, right - 1, 2);
}

/* a block of n lines from page baseline y0, those wholly in view */
static void lines(const char *s, unsigned char y0, unsigned char n, unsigned char max)
{
    unsigned char first = 0, last;
    unsigned lo = off + 7, hi = off + viewH - 3;        /* where baselines may be, from the page's top */

    if (!n || hi < y0)
        return;
    if (lo > y0)
        first = (lo - y0 + STEP - 1) / STEP;
    last = (hi - y0) / STEP + 1;
    if (last > n)
        last = n;
    if (first < last)
        ui_wrap_part(s, first, last, top + y0 + first * STEP - off, textX, textW, STEP, max);
}

static void drawPicture(void)
{
    unsigned y = picY, h = state == PIC_SHOWN ? picH : BUTTON_H, skip = 0, end, x;

    if (state == PIC_NONE || y + h <= off || y >= off + viewH)
        return;
    if (state == PIC_SHOWN) {
        if (y < off) {
            skip = off - y;
            y = off;
        }
        end = picY + h;
        if (end > off + viewH)
            end = off + viewH;
        /* centred in the page (wider than the text: its margins left out) */
        pic.pic_ptr = picData;
        pic.x = (left + (right - BAR_W - left - cards * 8) / 2) / 8;
        pic.y = top + y - off;
        pic.width = cards;
        pic.height = end - y;
        BitmapClip(0, 0, skip, &pic);
        return;
    }
    if (y < off || y + BUTTON_H > off + viewH)
        return;     /* the button or the line only when wholly in view */
    y = top + y - off;
    if (state == PIC_BUTTON) {
        x = textX + (textW - BUTTON_W) / 2;
        ui_rect(y, y + BUTTON_H - 1, x, x + BUTTON_W - 1);
        FrameRectangle(0xff);
        ui_text("Show picture", y + 11, x + 18);
    } else
        ui_text(msg, y + 11, textX);
}

static void draw(void)
{
    box(top, bot, left, right - BAR_W, 0);
    lines(P.title, TITLE_Y, titleLines, 3);
    if (P.when[0])
        lines(P.when, whenY, 1, 1);
    lines(P.text, textY, textLines, MAXTEXT);
    drawPicture();
    drawBar();
}

static void scroll(signed char dir, unsigned by)
{
    unsigned o = off;
    if (dir < 0)
        o = o > by ? o - by : 0;
    else
        o = o + by < most ? o + by : most;
    if (o != off) {
        off = o;
        draw();
    }
}

/* the picture's state changed: the page drawn again, or (all), only from the picture down and the scroll bar */
static void show(unsigned char s, const char *m, unsigned char all)
{
    unsigned char y;
    state = s;
    msg = m;
    height = picY + (s == PIC_SHOWN ? picH : (s == PIC_NONE ? 0 : BUTTON_H)) + 6;
    most = height > viewH ? height - viewH : 0;
    if (off > most) {
        off = most;
        all = 1;
    }
    if (all || picY < off)
        draw();
    else if (picY < off + viewH) {
        y = top + picY - off;
        box(y, bot, left, right - BAR_W, 0);
        drawPicture();
        drawBar();
    }
}

static unsigned number(const char *s)
{
    unsigned n = 0;
    while (*s >= '0' && *s <= '9')
        n = n * 10 + (*s++ - '0');
    return n;
}

/* the picture into memory; the page drawn again with it (or with why not) */
static void load(void)
{
    static char *f[4];
    static char *buf, *p, *nl;
    static unsigned max, need;
    unsigned char n, tries;
    int got;

    buf = P.buf;
    max = P.max;
    if (state != PIC_MSG)
        show(PIC_MSG, "Getting the picture...", 0);
    for (tries = 0; tries < 2; ++tries) {
        if (max < 64)
            break;
        sprintf(url, "%s/v1/picture?id=%s&w=%u&h=%u&bytes=%u&par=%u&max=%u", prefs.server, P.picId,
                ARTICLE_PIC_W, ARTICLE_PIC_H, ARTICLE_PIC_BYTES, PIXEL_ASPECT, max - 1);
        got = http_get(url, buf, max);
        if (got < 0) {
            sprintf(err, "No picture: %.27s", ui_fn_reason());
            show(PIC_MSG, err, 0);
            return;
        }
        nl = strchr(buf, '\n');
        if (!nl) {
            show(PIC_MSG, "No picture: a bad answer.", 0);
            return;
        }
        *nl = 0;
        f[0] = buf;
        for (n = 1, p = buf; *p && n < 4; ++p)
            if (*p == '|') {
                *p = 0;
                f[n++] = p + 1;
            }
        if (n == 4 && !strcmp(f[0], "PIC")) {
            cards = number(f[1]);
            picH = number(f[2]);
            picData = nl + 1;
            if ((unsigned)got < (unsigned)(picData - buf) + number(f[3]) || !cards || !picH
                || cards * 8 > right - BAR_W - left) {
                show(PIC_MSG, "No picture: it didn't all come.", 0);
                return;
            }
            show(PIC_SHOWN, 0, 0);
            return;
        }
        if (n == 2 && !strcmp(f[0], "BIG") && P.room) {
            need = number(f[1]) + 1;
            buf = P.room(need, &max);
            if (buf && max >= need)
                continue;
            break;
        }
        sprintf(err, "%.39s", n > 1 ? f[1] : "No picture.");
        show(PIC_MSG, err, 0);
        return;
    }
    show(PIC_MSG, "No room for the picture.", 0);
}

void ui_article_open(unsigned char load_it)
{
    top = P.area.top;
    bot = P.area.bot;
    left = P.area.left;
    right = P.area.right;
    viewH = bot - top + 1;
    textX = left + 6;
    textW = right - BAR_W - 6 - textX;
    off = 0;
    titleLines = ui_wrap_part(P.title, 0, 0, 0, 0, textW, STEP, 3);
    textLines = ui_wrap_part(P.text, 0, 0, 0, 0, textW, STEP, MAXTEXT);
    whenY = TITLE_Y + titleLines * STEP + 4;
    textY = P.when[0] ? whenY + 14 : whenY;
    picY = textLines ? textY + (textLines - 1) * STEP + 10 : textY;
    /* the page drawn once: with "Getting the picture..." when it's loaded at once */
    if (P.picId[0] && load_it) {
        show(PIC_MSG, "Getting the picture...", 1);
        load();
    } else
        show(P.picId[0] ? PIC_BUTTON : PIC_NONE, 0, 1);
}

unsigned char ui_article_click(void)
{
    unsigned char y = mouseYPos;
    unsigned px = mouseXPos, py, x;

    if (y < top || y > bot || px < left || px > right)
        return 0;
    if (px > right - BAR_W) {
        if (!most)
            return 0;
        if (y < top + 10)
            scroll(-1, STEP);
        else if (y > bot - 10)
            scroll(1, STEP);
        else
            scroll(y < top + viewH / 2 ? -1 : 1, viewH - STEP);
        return 1;
    }
    if (state == PIC_BUTTON && picY >= off) {
        py = top + picY - off;
        x = textX + (textW - BUTTON_W) / 2;
        if (y >= py && y < py + BUTTON_H && px >= x && px < x + BUTTON_W) {
            load();
            return 1;
        }
    }
    return 0;
}

unsigned char ui_article_key(char key)
{
    if (key == KEY_UP || key == '-')
        scroll(-1, KEY_STEP);
    else if (key == KEY_DOWN || key == '=')
        scroll(1, KEY_STEP);
    else
        return 0;
    return 1;
}
