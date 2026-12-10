/*
 * FujiNet Books, record 2 (books.h): a work, a page at a time
 *
 *   GET <server>/v1/books/page?id=<id>&p=<n>&w=300&lines=13   (or pos=<character>: the page it's on, opening the
 *       book where the shelf says it was left: a place kept by the text, not the page's number, so that it's still
 *       right if the server lays the book out another way)
 *       PAGE|<n>|<pages>|<pos>|<chapter>, then a row each, top to bottom:
 *       L|<x>|<text>  (x: pixels from the text's left; an empty L: an empty row), I|<picture>|<x>|<label>|<caption>:
 *       a picture's button over two rows (the second an empty L), its label the caption or how to see it
 *
 * The server laid the page out in the reading font for this screen: its lines are drawn as they are. The header:
 * the chapter, and the page of how many. Space, the right arrow (*), N or a click in the page's right half: the
 * next page; the left arrow (+), P or a click in its left half: the one before; C the contents (contents.c), G a
 * page or a percent asked for; B the bookmarks, M this page marked (marks.c); ESC: the shelf. A picture is a
 * button with its caption: a click on it or RETURN shows it (picture.c). The next page is fetched as soon as one
 * is shown (two in BUF), so that turning to it is at once; going back, the page that was shown is kept as the
 * next.
 */

#include <geos.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "fujinet.h"
#include "ui.h"
#include "books.h"
#include "askpage.h"

#define HEAD_Y 26           /* the header's baseline */
#define HEAD_LINE 29

static char *cur, *nxt;                /* (no starting values: they'd be read again with the record, after help) */
static unsigned nextNo;                 /* the page in nxt, 0: none */
static unsigned char picTop;            /* the page's picture button's top row, 0xff: none */
static char *picAt, *capAt;             /* its id and caption (in cur) */
static char *f[5];

static unsigned width(const char *s)
{
    unsigned w = 0;
    for (; *s; ++s)
        if ((unsigned char)*s >= 32)
            w += GetCharWidth(*s);
    return w;
}

/* page n into buf, 0-terminated (n 0: the one at bookPos): 1 if it came */
static unsigned char fetch(unsigned n, char *buf)
{
    sprintf(url, "%s/v1/books/page?id=%u&w=%u&lines=%u&font=%s", server, bookId, TEXT_W, LINES, fontArg);
    if (n)
        sprintf(url + strlen(url), "&p=%u", n);
    else
        sprintf(url + strlen(url), "&pos=%lu", bookPos);
    if (http_get(url, buf, PAGE_MAX) < 0 || strncmp(buf, "PAGE|", 5)) {
        if (!strncmp(buf, "ERR|", 4))
            ui_message("The server says:", buf + 4);
        else
            ui_net_error("Can't get the page.", server);
        return 0;
    }
    return 1;
}

static void clear(void)
{
    SetPattern(0);
    ui_rect(UI_MENU_H + 1, 199, 0, 319);
    Rectangle();
}

static void head(const char *chapter)
{
    unsigned w;
    clear();
    book_font();
    PutString((char *)chapter, HEAD_Y, TEXT_X);
    sprintf(row, "%u / %u", page, pages);
    w = width(row);
    PutString(row, HEAD_Y, TEXT_X + TEXT_W - w);
    ui_rect(HEAD_LINE, HEAD_LINE, TEXT_X, TEXT_X + TEXT_W);
    FrameRectangle(0xff);
}

/* the page in buf drawn (its lines split in place: it's drawn once) */
static void show(char *buf)
{
    char *p, *nl;
    unsigned char r = 0, y = TEXT_Y, top;

    picTop = 0xff;
    for (p = buf; p && *p; p = nl) {
        nl = strchr(p, '\n');
        if (nl)
            *nl++ = 0;
        if (!strncmp(p, "PAGE|", 5)) {
            if (split(p, f, 5) == 5) {
                page = atoi(f[1]);
                pages = atoi(f[2]);
                bookPos = atol(f[3]);
                head(f[4]);
            }
        } else if (p[0] == 'L' && p[1] == '|' && r < LINES) {
            if (split(p, f, 3) == 3 && *f[2]) {
                PutString(CPLAINTEXT, 0, 0);
                PutString(f[2], y, TEXT_X + atoi(f[1]));
            }
            ++r;
            y += STEP;
        } else if (p[0] == 'I' && p[1] == '|' && r + 1 < LINES) {
            f[4] = 0;
            if (split(p, f, 5) >= 4) {
                picTop = r;
                picAt = f[1];
                capAt = f[4] ? f[4] : "";   /* (none: the book's title, over the picture) */
                top = TEXT_TOP + r * STEP;
                ui_rect(top + 2, top + 2 * STEP - 3, TEXT_X + 8, TEXT_X + TEXT_W - 8);
                FrameRectangle(0xff);
                PutString(CPLAINTEXT, 0, 0);
                PutString(f[3], top + STEP + 2, TEXT_X + atoi(f[2]));
            }
            ++r;
            y += STEP;
        }
    }
    PutString(CPLAINTEXT, 0, 0);
    UseSystemFont();
}

/* the next page fetched while this one is read */
static void ahead(void)
{
    nextNo = 0;
    if (page < pages && fetch(page + 1, nxt))
        nextNo = page + 1;
}

/* page n: the one fetched ahead already, or fetched now */
static void to(unsigned n)
{
    char *t;
    unsigned was = page;

    if (!n || n > pages || n == page)
        return;
    if (n == nextNo) {
        t = cur, cur = nxt, nxt = t;        /* fetched already */
        show(cur);
        pause_start();
        ahead();
        return;
    }
    if (!fetch(n, nxt))
        return;
    t = cur, cur = nxt, nxt = t;
    nextNo = n + 1 == was ? was : 0;        /* a page back: the page that was shown is the next one */
    show(cur);
    pause_start();
    if (!nextNo)
        ahead();
}

static void turn(signed char by)
{
    to(page + by);
}

/* G and the book menu's "go to page": a page asked for (askpage.h) */
void page_goto(void)
{
    to(ask_page());
}

/* the page's picture, on a screen of its own (SCR_PICTURE) */
static void picture(void)
{
    if (!*picAt) {
        ui_message("This server has no pictures.", "");
        return;
    }
    strncpy(picId, picAt, sizeof(picId) - 1);
    strncpy(picCaption, *capAt ? capAt : bookTitle, sizeof(picCaption) - 1);
    picFrom = SCR_PAGE;
    want = SCR_PICTURE;
}

static unsigned char key(char k)
{
    if (k == CR && picTop != 0xff) {
        picture();
        return 1;
    }
    if (k == ' ' || k == KEY_RIGHT || k == '*' || k == 'n' || k == 'N' || k == KEY_DOWN || k == '=') {
        turn(1);
        return 1;
    }
    if (k == KEY_LEFT || k == '+' || k == 'p' || k == 'P' || k == KEY_UP || k == '-') {
        turn(-1);
        return 1;
    }
    if (k == 'c' || k == 'C') {
        want = SCR_CONTENTS;
        return 1;
    }
    if (k == 'g' || k == 'G') {
        page_goto();
        return 1;
    }
    if (k == 'b' || k == 'B' || k == 'm' || k == 'M') {
        markAdd = k == 'm' || k == 'M';     /* (M: the bookmarks screen marks this page as it opens) */
        want = SCR_MARKS;
        return 1;
    }
    return 0;
}

static unsigned char click(void)
{
    unsigned char r;
    if (mouseYPos < TEXT_TOP)
        return 0;
    r = (mouseYPos - TEXT_TOP) / STEP;
    if (picTop != 0xff && (r == picTop || r == picTop + 1)) {
        picture();
        return 1;
    }
    turn(mouseXPos < 160 ? -1 : 1);
    return 1;
}

void page_open(void)
{
    unsigned n;

    screenKey = key;
    screenClick = click;
    nextNo = 0;
    cur = BUF;
    nxt = BUF + PAGE_MAX;
    listOk = 0;                             /* (BUF is the pages') */
    clear();
    UseSystemFont();
    ui_text("Getting the page...", HEAD_Y, TEXT_X);
    n = jumpTo ? jumpTo : bookPos ? 0 : 1;  /* the contents' page, or where it was left */
    jumpTo = 0;
    if (!fetch(n, cur)) {
        want = SCR_LIST;
        return;
    }
    show(cur);
    pause_start();
    ahead();
}
