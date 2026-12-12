/*
 * FujiNet Books, record 8 (books.h): the bookmarks of the book being read, and marking its page
 *
 * The "Book Marks" file (a GEOS data file, as the shelf's) keeps every book's marks, each a work and the place's
 * first character (struct mark): kept by the text, as the shelf's place, so a mark is still right if the server
 * lays the book out another way. The server says where each is now:
 *
 *   GET <server>/v1/books/marks?id=<id>&at=<pos>,<pos>...&w=300&lines=13
 *       MARKS|<n>|<pages>, then M|<pos>|<page>|<chapter>|<the page's first words> each, in the order asked
 *
 * The list is the book's marks in the book's order: the chapter and first words, the page on the right. J, RETURN,
 * a double click or "Jump to mark": that page; M or "Mark this page": the page being read marked (M on the page
 * comes here to do it, markAdd); D, DEL or "Delete": the mark picked taken away; G: a page or a percent
 * (askpage.h); B, ESC or "Back": the page being read (B there opens this screen: B goes back and forth).
 */

#include <geos.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "fujinet.h"
#include "ui.h"
#include "datafile.h"
#include "books.h"
#include "askpage.h"

#define MARKS_NAME "Book Marks"
#define MARK_MAX 100        /* in the file, all the books' */
#define BOOK_MARKS 12       /* a book's (their places fit in the request's url) */
#define BAR_TOP (194 - 12)
#define BTN_N 4

struct mark {
    unsigned id;
    unsigned long pos;
};

#define MARKS ((struct mark *)(BUF + 0x1200))   /* the file (600 bytes at most); BUF below it: the server's answer */
#define ANSWER_MAX 0x1200

static struct window listArea = { 33, BAR_TOP - 3, 8, 311 };
static ui_list list;
static unsigned char total;                     /* marks in the file */
static unsigned char n;                         /* this book's */
static unsigned char which[BOOK_MARKS];         /* each one's in MARKS, in the book's order */
static unsigned at[BOOK_MARKS];                 /* its page */
static char *chapter[BOOK_MARKS], *words[BOOK_MARKS];
static char *f[5];
static const char *const btn[BTN_N] = {     /* (the key's letter underlined) */
    CULINEON "J" CULINEOFF "ump to mark", CULINEON "M" CULINEOFF "ark this page", CULINEON "D" CULINEOFF "elete",
    CULINEON "B" CULINEOFF "ack"
};
static unsigned btnX[BTN_N + 1];

static void drawRow(unsigned char i, unsigned char y, unsigned left, unsigned right)
{
    sprintf(row, "%u", at[i]);
    ui_text(row, y, right - ui_width(row));
    sprintf(row, "%s: %s", chapter[i], words[i]);
    ui_text_fit(row, y, left, right - left - 32);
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
}

static void load(void)
{
    total = 0;
    if (FindFile(MARKS_NAME) || ReadFile(&dirEntryBuf.n_block, (char *)MARKS, MARK_MAX * sizeof(struct mark)))
        return;
    total = (r7 - (unsigned)MARKS) / sizeof(struct mark);
}

static void save(void)
{
    unsigned char err;
    ui_status(&win, "Saving the bookmarks...");
    err = save_data(MARKS_NAME, "Book Marks  V1.0", 0, MARKS, total * sizeof(struct mark), HDR);
    ui_status(&win, "");
    if (err) {
        sprintf(row, "Disk error %u", err);
        ui_message("Can't save the bookmarks.", row);
    }
}

/* this book's marks (which[]), in the book's order */
static void mine(void)
{
    unsigned char i, j;

    n = 0;
    for (i = 0; i < total; ++i)
        if (MARKS[i].id == bookId && n < BOOK_MARKS) {
            for (j = n++; j && MARKS[which[j - 1]].pos > MARKS[i].pos; --j)
                which[j] = which[j - 1];
            which[j] = i;
        }
}

/* where each is now (the server's), 1 if it answered */
static unsigned char fetch(void)
{
    char *p, *nl;
    unsigned char i = 0;

    if (!n)
        return 1;
    ui_status(&win, "Getting the bookmarks...");
    sprintf(url, "%s/v1/books/marks?id=%u&w=%u&lines=%u&font=%s&at=", server, bookId, TEXT_W, LINES, fontArg);
    for (i = 0; i < n; ++i)
        sprintf(url + strlen(url), i ? ",%lu" : "%lu", MARKS[which[i]].pos);
    if (http_get(url, BUF, ANSWER_MAX) < 0) {
        ui_status(&win, "");
        ui_net_error("Can't get the bookmarks.", server);
        return 0;
    }
    ui_status(&win, "");
    i = 0;
    for (p = BUF; p && *p; p = nl) {
        nl = strchr(p, '\n');
        if (nl)
            *nl++ = 0;
        if (!strncmp(p, "M|", 2) && i < n && split(p, f, 5) == 5) {
            at[i] = atoi(f[2]);
            chapter[i] = f[3];
            words[i++] = f[4];
        } else if (!strncmp(p, "ERR|", 4)) {
            ui_message("The server says:", p + 4);
            return 0;
        }
    }
    for (; i < n; ++i) {                    /* (none: shown as the page being read) */
        at[i] = 0;
        chapter[i] = words[i] = "";
    }
    return 1;
}

static void draw(void)
{
    list.count = n;
    if (list.sel != 0xff && list.sel >= n)
        list.sel = n ? n - 1 : 0xff;
    if (list.sel != 0xff && list.sel >= list.top + list.rows)
        list.top = list.sel - list.rows + 1;
    if (list.top + list.rows > n)
        list.top = n > list.rows ? n - list.rows : 0;
    ui_list_draw(&list);
    if (!n) {
        ui_text("No bookmarks in this book yet.", listArea.top + 12, listArea.left + 6);
        ui_text("M on a page, or \"Mark this page\", marks it.", listArea.top + 24, listArea.left + 6);
    }
    buttons();                              /* (the status line, where saving and fetching said so, is theirs) */
}

/* the list again, the mark of the place pos picked */
static void refresh(unsigned long pos)
{
    unsigned char i;
    mine();
    if (!fetch())
        n = 0;
    list.sel = 0xff;
    for (i = 0; i < n; ++i)
        if (MARKS[which[i]].pos == pos)
            list.sel = i;
    if (list.sel == 0xff && n)              /* (none of this place: the first) */
        list.sel = 0;
    draw();
}

/* the page being read marked */
static void mark(void)
{
    unsigned char i;

    for (i = 0; i < total; ++i)
        if (MARKS[i].id == bookId && MARKS[i].pos == bookPos) {
            refresh(bookPos);               /* (marked already: picked) */
            return;
        }
    mine();
    if (n >= BOOK_MARKS || total >= MARK_MAX) {
        sprintf(row, "A book can have %u, and all of them %u.", BOOK_MARKS, MARK_MAX);
        ui_message("There are as many bookmarks as there can be.", row);
        return;
    }
    MARKS[total].id = bookId;
    MARKS[total++].pos = bookPos;
    save();
    refresh(bookPos);
}

static void removeMark(void)
{
    unsigned char k;
    unsigned long pos;

    if (list.sel == 0xff || list.sel >= n)
        return;
    k = which[list.sel];
    pos = list.sel + 1 < n ? MARKS[which[list.sel + 1]].pos : list.sel ? MARKS[which[list.sel - 1]].pos : 0;
    memmove(MARKS + k, MARKS + k + 1, (total - k - 1) * sizeof(struct mark));
    --total;
    save();
    refresh(pos);                           /* (the next one picked, or the one before) */
}

static void goThere(unsigned char i)
{
    if (i < n) {
        bookPos = MARKS[which[i]].pos;      /* (the page screen opens at bookPos) */
        jumpTo = 0;
        want = SCR_PAGE;
    }
}

static void action(unsigned char b)
{
    if (b == 0)
        goThere(list.sel);
    else if (b == 1)
        mark();
    else if (b == 2)
        removeMark();
    else
        want = SCR_PAGE;
}

/* G and the book menu's "go to page" */
void marks_goto(void)
{
    unsigned p = ask_page();
    if (p) {
        jumpTo = p;
        want = SCR_PAGE;
    }
}

static unsigned char key(char k)
{
    if (ui_list_key(&list, k))
        return 1;
    if (k == 'j' || k == 'J')
        goThere(list.sel);
    else if (k == 'm' || k == 'M')
        mark();
    else if (k == 'd' || k == 'D' || k == KEY_DELETE || k == 8)
        removeMark();
    else if (k == 'g' || k == 'G')
        marks_goto();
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

void marks_open(void)
{
    screenKey = key;
    screenClick = click;
    listOk = 0;                             /* (BUF is the bookmarks') */
    SetPattern(2);
    ui_rect(UI_MENU_H + 1, 199, 0, 319);
    Rectangle();
    ui_window(&win, "Bookmarks");
    ui_list_init(&list, &listArea);
    list.draw = drawRow;
    list.picked = 0;                        /* (ui_list_init leaves them: this record's data is what the last
                                               record left there) */
    list.opened = goThere;
    load();
    if (markAdd) {
        markAdd = 0;
        mark();
    } else {
        refresh(bookPos);                   /* (the mark of the page being read, if it has one, picked) */
    }
}
