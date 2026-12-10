/*
 * FujiNet Books, record 6 (books.h): a picture as wide as the screen (a page's, or a work's cover), panned up and
 * down
 *
 *   GET <server>/v1/picture?id=<id>&w=304&h=1200&par=<857|1040>&max=<room>&y=<row>&rows=<n>
 *       PIC|<cards>|<rows>|<bytes>|<height>, then those rows of the picture, compacted (BitmapUp's): as many of n
 *       as fit the room. The server makes the picture once at its whole height and keeps it.
 *
 * The screen's view is filled from the top a piece at a time, each drawn as it comes. A picture shorter than the
 * view is centred in it. Scrolling, the rows still in view are moved (the screen's memory, then GEOS's back buffer
 * for menus and dialogs to restore) and only the rows new to it are fetched, into a strip cleared for them. Down (=, SPACE) and up (-) half a view, T and B its top and bottom; a click in the view's
 * lower half down, in its upper half up (or back, when there's no more to see); ESC, RETURN or a click on the
 * header: back. BUF is the pieces' (the screen gone back to fetches its own again).
 */

#include <geos.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "fujinet.h"
#include "platform.h"
#include "ui.h"
#include "books.h"

#define HEAD_Y 26           /* the header's baseline, its rule (as the page's) */
#define HEAD_LINE 29
#define VIEW_TOP 31
#define VIEW_H (200 - VIEW_TOP)
#define PIC_W 304
#define PIC_H 1200          /* (the server's MAX_TALL) */

static unsigned top, total;             /* the view's first row; the picture's rows, 0: not known yet */
static struct iconpic pic;
static char *f[5];

static void head(void);

/* what went wrong, in the view (none of the picture come: there's nothing to see but this, then) */
static void message(const char *s)
{
    ui_text(s, VIEW_TOP + 20, TEXT_X);
    if (!total) {
        total = 1;
        head();
    }
}

static void head(void)
{
    const char *hint = !total ? "Getting the picture..." : total > VIEW_H ? "Up, down: more.  ESC: back"
                                                                          : "ESC: back";
    unsigned w = ui_width(hint);
    SetPattern(0);
    ui_rect(UI_MENU_H + 1, HEAD_LINE - 1, 0, 319);
    Rectangle();
    ui_text_fit(picCaption, HEAD_Y, TEXT_X, TEXT_W - w - 12);
    ui_text(hint, HEAD_Y, TEXT_X + TEXT_W - w);
    ui_rect(HEAD_LINE, HEAD_LINE, TEXT_X, TEXT_X + TEXT_W);
    FrameRectangle(0xff);
}

/* the view's rows at to end (from its top), the picture's from row top + at: its pieces fetched and drawn */
static void fill(unsigned at, unsigned end)
{
    unsigned base = VIEW_TOP, n, bytes;
    int got;
    char *nl;
    unsigned char hadTotal = total != 0;

    while (at < end && (!total || top + at < total)) {
        sprintf(url, "%s/v1/picture?id=%s&w=%u&h=%u&par=%u&max=%u&y=%u&rows=%u", server, picId, PIC_W, PIC_H,
                PIXEL_ASPECT, BUF_SIZE - 1, top + at, end - at);
        got = http_get(url, BUF, BUF_SIZE);
        if (got < 0) {
            message(ui_fn_reason());
            return;
        }
        nl = strchr(BUF, '\n');
        if (!nl) {
            message("The picture didn't come.");
            return;
        }
        *nl = 0;
        if (split(BUF, f, 5) < 5 || strcmp(f[0], "PIC")) {
            message(!strcmp(f[0], "ERR") ? f[1] : "The picture is too big to show.");
            return;
        }
        n = atoi(f[2]);
        bytes = atoi(f[3]);
        total = atoi(f[4]);
        if ((unsigned)got < (unsigned)(nl + 1 - BUF) + bytes || !n) {
            message("The picture didn't all come.");
            return;
        }
        if (total < VIEW_H)                 /* (all of it in view: centred) */
            base = VIEW_TOP + (VIEW_H - total) / 2;
        pic.pic_ptr = nl + 1;
        pic.x = (40 - atoi(f[1])) / 2;
        pic.y = base + at;
        pic.width = atoi(f[1]);
        pic.height = n;
        BitmapUp(&pic);
        at += n;
    }
    if (!hadTotal)
        head();                             /* (its hint: whether there's more to see) */
}

/* the view's rows moved up (by > 0) or down by rows, on the screen (GEOS's back buffer: imprint, after) */
static void move(int by)
{
    if (by > 0)
        memmove(SCREEN_ROW(VIEW_TOP), SCREEN_ROW(VIEW_TOP + by), (VIEW_H - by) * 40);
    else
        memmove(SCREEN_ROW(VIEW_TOP - by), SCREEN_ROW(VIEW_TOP), (VIEW_H + by) * 40);
}

/* the view's rows at to end, white */
static void clear(unsigned at, unsigned end)
{
    SetPattern(0);
    ui_rect(VIEW_TOP + at, VIEW_TOP + end - 1, 0, 319);
    Rectangle();
}

static void imprint(void)
{
    ui_rect(VIEW_TOP, 199, 0, 319);
    ImprintRectangle();
}

static void scroll(int by)
{
    long t = (long)top + by;
    if (total <= VIEW_H)
        return;
    if (t > (long)(total - VIEW_H))
        t = total - VIEW_H;
    if (t < 0)
        t = 0;
    by = (int)(t - top);
    if (!by)
        return;
    top = (unsigned)t;
    if (by > 0 && by < VIEW_H) {            /* down: the lower rows up, the new ones below them */
        move(by);
        clear(VIEW_H - by, VIEW_H);
        fill(VIEW_H - by, VIEW_H);
    } else if (by < 0 && -by < VIEW_H) {    /* up: the upper rows down, the new ones above */
        move(by);
        clear(0, -by);
        fill(0, -by);
    } else {                                /* (a jump: all of it) */
        clear(0, VIEW_H);
        fill(0, VIEW_H);
    }
    imprint();
}

static unsigned char key(char k)
{
    if (k == KEY_DOWN || k == '=' || k == ' ')
        scroll(VIEW_H / 2);
    else if (k == KEY_UP || k == '-')
        scroll(-(VIEW_H / 2));
    else if (k == 't' || k == 'T')
        scroll(-(int)top);
    else if (k == 'b' || k == 'B')
        scroll(total);
    else if (UI_KEY_BACK(k) || k == CR)
        want = picFrom;
    else
        return 0;
    return 1;
}

static unsigned char click(void)
{
    if (mouseYPos <= UI_MENU_H)             /* (the menus': one closed by a click there) */
        return 0;
    if (mouseYPos < VIEW_TOP || total <= VIEW_H)
        want = picFrom;
    else
        scroll(mouseYPos < VIEW_TOP + VIEW_H / 2 ? -(VIEW_H / 2) : VIEW_H / 2);
    return 1;
}

void picture_open(void)
{
    screenKey = key;
    screenClick = click;
    listOk = 0;                             /* (BUF is the picture's) */
    top = total = 0;
    head();
    clear(0, VIEW_H);
    fill(0, VIEW_H);
}
