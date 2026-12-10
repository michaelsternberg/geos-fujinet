/*
 * FujiNet Reader, record 3 (reader.h): a post, a page at a time
 *
 *   GET <server>/v1/reader/post?id=<id>&key=<key>&page=<n>&max=2000&pics=1&<query>
 *       POST|<page>|<pages>|<title>|<when>, then H|<heading>, T|<paragraph>, P|<picture id>, C|<code line> in order
 *
 * C lines (a <pre>'s, or a table's) are a block together, drawn in a fixed-width font (codefont.h, X11's 6x9:
 * GEOS's own are proportional) so that their columns line up; the server breaks them at the columns the page has
 * (cols=), in ASCII.
 *
 * The page's blocks in order under the title, scrolling (the scroll bar; up and down a few lines; the space bar
 * and right a screen at a time, on to the next page, left a screen back, to the previous page's last screen: the
 * screens a screen less a line apart from the page's top, the last one past the page's end, so that a screen's
 * first line follows the last one's; the keys the arrows are on, - = + *, as the arrows); N and P the next and
 * previous page, T and B the post's top and bottom (help.c lists the keys). One picture in memory at a time: the page's
 * first is loaded as it opens (options' pictures on), the others are "Show picture" buttons, and showing one puts
 * the last one back to its button. A picture needs more memory than the posts' list leaves: the page moves to
 * BUF's start and the list is dropped (stories.c fetches it again on the way back).
 * Positions are 16 bits: a page is taller than 255 lines of pixels.
 */

#include <geos.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include "fujinet.h"
#include "ui.h"
#include "prefs.h"
#include "reader.h"

#pragma static-locals(on)

#define STEP 11             /* a text line */
#define KEY_STEP (4 * STEP)
#define BAR_W 11
#define BUTTON_H 16
#define BUTTON_W 104
#define TITLE_Y 10          /* the title's first baseline, from the page's top */
#define GAP 5               /* between paragraphs */
/* a screen key's step: a line is drawn when its baseline is from off + 7 to off + viewH - 3 (lines()), so a line is
   on one screen or the next, never both, never neither */
#define SCREEN (viewH - STEP + 2)
#define MAXBLOCKS 64
#define PIC_W 288
#define PIC_H 190
#define PIC_BYTES 4800
#include "codefont.h"
#define AT_TOP 0
#define AT_OFF 1
#define AT_LAST 2           /* the last screen (as the screen keys reach it) */
#define AT_END 3            /* its end at the view's bottom */

static char kind[MAXBLOCKS];            /* 'H' 'T' 'P' 'C' (C: its lines, each "\0C|" after the last) */
static char *btext[MAXBLOCKS];          /* its text (a heading's starting with the bold code), a picture's id */
static unsigned char blines[MAXBLOCKS];
static unsigned by[MAXBLOCKS];          /* its top, from the page's top */
static unsigned char nblocks, pages, titleLines;
static char *ptitle, *pwhen, *text0;
static unsigned textLen, whenY, bodyY;
static const char getting[] = "Getting the picture...";
static unsigned char resume;           /* where the page opens: AT_TOP, AT_OFF (where it was: postOff), ... */
static unsigned char shown = 0xff, msgBlock = 0xff, cards, picH;
static char *picData;
static char msg[40];
static unsigned off, height, most;
static unsigned vEnd, vBase;            /* the view's end (off + viewH), and off - top: a page's y - vBase on the screen */
static unsigned char top, bot, viewH;
static unsigned left, right, textX, textW;
static struct iconpic pic;
static char *f[5];                      /* a line's fields (split) */

static void box(unsigned char t, unsigned char b, unsigned l, unsigned r, unsigned char pattern)
{
    SetPattern(pattern);
    ui_rect(t, b, l, r);
    Rectangle();
}

static void view(void)
{
    vEnd = off + viewH;
    vBase = off - top;
}

static void drawBar(void)
{
    postOff = off;          /* (where the page is: kept, record 0's) */
    if (most)
        ui_scrollbar(&listArea, viewH, height, off);
    else
        box(top, bot, right - BAR_W + 1, right, 0);
}

/* n wrapped lines from baseline y0 (from the page's top), those wholly in view */
static void lines(const char *s, unsigned y0, unsigned char n)
{
    unsigned lo = off + 7, hi = vEnd - 3;        /* where baselines may be */
    unsigned first = 0, last;

    if (!n || hi < y0 || y0 + (n - 1) * STEP < lo)
        return;
    if (lo > y0)
        first = (lo - y0 + STEP - 1) / STEP;
    last = (hi - y0) / STEP + 1;
    if (last > n)
        last = n;
    if (first < last)
        ui_wrap_part(s, (unsigned char)first, (unsigned char)last, y0 + first * STEP - vBase, textX, textW,
                     STEP, 255);
}

static unsigned blockH(unsigned char i)
{
    if (kind[i] == 'P')
        return (i == shown ? picH : BUTTON_H) + 6;
    return blines[i] * STEP + GAP;
}

static void layout(void)
{
    unsigned char i;
    unsigned y = bodyY;
    for (i = 0; i < nblocks; ++i) {
        by[i] = y;
        y += blockH(i);
    }
    height = y + 4;
    most = height > viewH ? height - viewH : 0;
    if (off > most)
        off = most;
}

static unsigned buttonX(void)
{
    return textX + (textW - BUTTON_W) / 2;
}

static void drawPicture(unsigned char i)
{
    unsigned y = by[i] + 2, h = i == shown ? picH : BUTTON_H, skip = 0, end;

    if (y + h <= off || y >= vEnd)
        return;
    if (i == shown) {
        if (y < off) {
            skip = off - y;
            y = off;
        }
        end = by[i] + 2 + h;
        if (end > vEnd)
            end = vEnd;
        pic.pic_ptr = picData;
        pic.x = (left + (right - BAR_W - left - cards * 8) / 2) / 8;
        pic.y = y - vBase;
        pic.width = cards;
        pic.height = end - y;
        BitmapClip(0, 0, skip, &pic);
        return;
    }
    if (y < off || y + BUTTON_H > vEnd)
        return;     /* the button or the line only when wholly in view */
    y -= vBase;
    if (i == msgBlock)
        ui_text(msg, y + 11, textX);
    else {
        h = buttonX();
        ui_rect(y, y + BUTTON_H - 1, h, h + BUTTON_W - 1);
        FrameRectangle(0xff);
        ui_text("Show picture", y + 11, h + 18);
    }
}

/* block i's code lines in view, in the fixed-width font */
static void code(unsigned char i)
{
    char *s = btext[i];
    unsigned y = by[i] + 9;
    unsigned char k;
    LoadCharSet((struct fontdesc *)codefont);
    for (k = 0; k < blines[i]; ++k, y += STEP) {
        if (y >= off + 7 && y <= vEnd - 3)
            PutString(s, y - vBase, textX);
        s += strlen(s) + 3;     /* the next line's text: after "\0C|" */
    }
    ui_use_font();
}

/* blocks from i down, those in view */
static void blocks(unsigned char i)
{
    for (; i < nblocks && by[i] < vEnd; ++i)
        if (kind[i] == 'P')
            drawPicture(i);
        else if (kind[i] == 'C')
            code(i);
        else
            lines(btext[i], by[i] + 9, blines[i]);
}

static void clear(void)
{
    view();
    box(top, bot, left, right - BAR_W, 0);
}

static void draw(void)
{
    clear();
    lines(ptitle, TITLE_Y, titleLines);
    if (pwhen[0])
        lines(pwhen, whenY, 1);
    blocks(0);
    drawBar();
}

/* block i changed (its picture came, or a line about it): laid out again, and only the page from it down drawn
   again, what's above it as it was (the whole page when it's above the view, or the view had to move) */
static void changed(unsigned char i)
{
    unsigned o = off, h = height;
    layout();
    if (resume == AT_LAST)  /* a page opening at its last screen: not drawn till its picture's in */
        return;
    if (by[i] < o) {        /* above the view: what's in view kept there (the view moved as much as the block grew) */
        o += height;
        o = o > h ? o - h : 0;
        off = o > most ? most : o;
        draw();
        return;
    }
    if (o != off) {
        draw();
        return;
    }
    view();
    if (by[i] < vEnd) {
        box(by[i] - vBase, bot, left, right - BAR_W, 0);
        blocks(i);
    }
    drawBar();
}

static void scroll(signed char dir, unsigned step)
{
    unsigned o = off;
    if (dir < 0)
        o = o > step ? o - step : 0;
    else if (o < most)     /* (past the end, a screen key's: not back up) */
        o = o + step < most ? o + step : most;
    if (o != off) {
        off = o;
        draw();
    }
}

/* the posts' list's memory for the page and a picture: the page moved to BUF's start */
static void room(void)
{
    unsigned char i;
    unsigned d = text0 - BUF;
    if (dropped || !d)
        return;
    memmove(BUF, text0, textLen);
    for (i = 0; i < nblocks; ++i)
        btext[i] -= d;
    ptitle -= d;
    pwhen -= d;
    text0 = BUF;
    dropped = 1;
}

static void say(unsigned char i, const char *m)
{
    msgBlock = i;
    strncpy(msg, m, sizeof(msg) - 1);
    changed(i);
}

/* block i's picture into memory after the page's text (the last one's place) */
static void loadPicture(unsigned char i)
{
    char *at, *nl;
    unsigned max, bytes;
    unsigned char n, was = shown;
    int got;

    shown = 0xff;
    if (was < i) {          /* the last picture, above, back to its button: redrawn from there (none: 0xff) */
        msgBlock = i;
        strcpy(msg, getting);
        changed(was);
    }
    if (BUF + BUF_SIZE - (text0 + textLen) < PIC_BYTES + 64)
        room();
    at = text0 + textLen + 1;
    max = BUF + BUF_SIZE - at;
    bytes = max - 64 < PIC_BYTES ? max - 64 : PIC_BYTES;
    if (msgBlock != i)          /* (a page opening has it drawn already) */
        say(i, getting);
    sprintf(url, "%s/v1/picture?id=%s&w=%u&h=%u&bytes=%u&par=%u&max=%u", prefs.server, btext[i], PIC_W, PIC_H,
            bytes, PIXEL_ASPECT, max - 1);
    got = http_get(url, at, max);
    if (got < 0) {
        sprintf(row, "No picture: %.27s", ui_fn_reason());
        say(i, row);
        return;
    }
    nl = strchr(at, '\n');
    if (!nl)
        goto short_;
    *nl = 0;
    n = split(at, f, 4);
    if (n == 4 && !strcmp(f[0], "PIC")) {
        cards = atoi(f[1]);
        picH = atoi(f[2]);
        picData = nl + 1;
        if ((unsigned)got < (unsigned)(picData - at) + atoi(f[3]) || !cards || !picH
                || cards * 8 > right - BAR_W - left) {
short_:
            say(i, "No picture: it didn't all come.");
            return;
        }
        shown = i;
        msgBlock = 0xff;
        changed(i);
        return;
    }
    say(i, n > 1 && !strcmp(f[0], "ERR") ? f[1] : "No picture: too big.");
}

/* the view where resume says (each fetchPage's or turn's caller sets it) */
static void place(void)
{
    unsigned o = 0;
    if (resume == AT_OFF)
        o = postOff > most ? most : postOff;
    else if (resume == AT_LAST)
        while (o < most)
            o += SCREEN;
    else if (resume == AT_END)
        o = most;
    off = o;
}

static int get(char *at)
{
    sprintf(url, "%s/v1/reader/post?id=%s&key=%s&page=%u&max=%u&pics=1&cols=%u&%s", prefs.server, feedId, postKey,
            page, PAGE_MAX, textW / CODEFONT_W, query());
    return http_get(url, at, PAGE_MAX + 240);
}

/* the page (page) from the server, its blocks laid out and drawn */
static void fetchPage(void)
{
    char *at = dropped ? BUF : BUF + used, *p, *nl;
    unsigned char i, n, c, last = 0;
    int got;

    nblocks = 0;
    shown = msgBlock = 0xff;
    off = 0;
    ui_status(&win, "Getting the page...");
    got = get(at);
    if (got > 0 && !strncmp(at, "UNKNOWN|", 8) && refind(feedId, feedUrl))
        got = get(at);
    if (got < 0 || strncmp(at, "POST|", 5)) {
        if (got < 0)
            ui_net_error("Can't get the post.", prefs.server);
        else
            ui_message("The server says:", strncmp(at, "ERR|", 4) ? "It can't send this post." : at + 4);
        want = SCR_STORIES;
        return;
    }
    text0 = at;
    textLen = got;
    at[got] = 0;
    nl = strchr(at, '\n');
    if (nl)
        *nl++ = 0;
    if (split(at, f, 5) == 5) {
        page = atoi(f[1]);
        pages = atoi(f[2]);
        f[3][-1] = BOLDON;          /* the title bold: its code where its field's separator was */
        ptitle = f[3] - 1;
        pwhen = f[4];
    } else {
        ptitle = pwhen = "";
    }
    for (p = nl; p && *p && nblocks < MAXBLOCKS; p = nl) {
        nl = strchr(p, '\n');
        if (nl)
            *nl++ = 0;
        c = *p;
        if (p[1] != '|' || !strchr("HTPC", c))
            continue;
        if (c == 'C' && last == 'C') {
            ++blines[i];            /* the code block's next line (lines are one after the other) */
            continue;
        }
        i = nblocks++;
        kind[i] = last = c;
        p += 2;
        if (c == 'H')
            *--p = BOLDON;          /* a heading bold */
        btext[i] = p;
        n = 0;
        if (c == 'C')
            n = 1;
        else if (c != 'P')
            n = ui_wrap_part(p, 0, 0, 0, 0, textW, STEP, 255);
        blines[i] = n;
    }
    titleLines = ui_wrap_part(ptitle, 0, 0, 0, 0, textW, STEP, 4);
    whenY = TITLE_Y + titleLines * STEP + 4;
    bodyY = pwhen[0] ? whenY + 6 : whenY - 6;
    /* the page's first picture is loaded as it opens (pictures on): the page drawn once, with the line saying so
       in its place, then only the picture and what's below it */
    for (i = 0; i < nblocks && kind[i] != 'P'; ++i)
        ;
    if (i < nblocks && strcmp(prefs.pictures, "off")) {
        msgBlock = i;
        strcpy(msg, getting);
    }
    layout();
    place();
    sprintf(row, "Page %u/%u. <- ->: screen; N, P: page; T, B: top, bot; RETURN: posts", page, pages);
    ui_status(&win, row);
    if (msgBlock == 0xff || resume != AT_LAST)
        draw();
    else                        /* the last screen and a picture: drawn once, as the picture makes the screens */
        clear();
    if (msgBlock != 0xff) {
        loadPicture(msgBlock);
        if (resume == AT_LAST) {
            place();
            draw();
            resume = AT_TOP;    /* (changed draws again) */
        }
    }
}

/* page to, at where (AT_...): fetched, or this one's view moved */
static void turn(unsigned char to, unsigned char where)
{
    if (!to || to > pages)
        return;
    resume = where;
    if (to != page) {
        page = to;
        fetchPage();
    } else {
        place();
        draw();
    }
}

static unsigned char key(char k)
{
    if (k == KEY_UP || k == '-')
        scroll(-1, KEY_STEP);
    else if (k == KEY_DOWN || k == '=')
        scroll(1, KEY_STEP);
    else if (k == ' ' || k == KEY_RIGHT || k == '*') {
        if (off < most) {
            off += SCREEN;
            draw();
        } else
            turn(page + 1, AT_TOP);
    } else if (k == KEY_LEFT || k == '+') {
        if (off)
            scroll(-1, SCREEN);
        else
            turn(page - 1, AT_LAST);
    } else if ((k |= 0x20) == 'n')      /* (n or N) */
        turn(page + 1, AT_TOP);
    else if (k == 'p')
        turn(page - 1, AT_TOP);
    else if (k == 't')
        turn(1, AT_TOP);
    else if (k == 'b')
        turn(pages, AT_END);
    else
        return 0;
    return 1;
}

static unsigned char click(void)
{
    unsigned char y = mouseYPos, i;
    unsigned px = mouseXPos, py;

    if (y < top || y > bot || px < left || px > right)
        return 0;
    if (px > right - BAR_W) {
        if (most) {
            if (y < top + 10)
                scroll(-1, STEP);
            else if (y > bot - 10)
                scroll(1, STEP);
            else
                scroll(y < top + viewH / 2 ? -1 : 1, SCREEN);
        }
        return 1;
    }
    for (i = 0; i < nblocks; ++i)
        if (kind[i] == 'P' && i != shown && i != msgBlock && by[i] + 2 >= off
                && by[i] + 2 + BUTTON_H <= vEnd) {
            py = by[i] + 2 - vBase;
            if (y >= py && y < py + BUTTON_H && px - buttonX() < BUTTON_W) {
                loadPicture(i);
                break;
            }
        }
    return 1;
}

void post_open(void)
{
    screenKey = key;
    screenClick = click;
    top = listArea.top;
    bot = listArea.bot;
    left = listArea.left;
    right = listArea.right;
    viewH = bot - top + 1;
    textX = left + 6;
    textW = right - BAR_W - 6 - textX;
    codeCols = textW / CODEFONT_W;
    /* another post: from its first page (the same one: where it was) */
    resume = !strcmp(postKey, itemKey[storyN]);    /* (AT_OFF, or AT_TOP) */
    if (!resume) {
        strcpy(postKey, itemKey[storyN]);
        page = 1;
    }
    ui_window(&win, feedName);
    fetchPage();
}
