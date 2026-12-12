/*
 * FujiNet Books, record 1 (books.h): the shelf (the works checked out, how far each is read), the library (its
 * works, by author or by title, all or one author's) or the library's authors: a list, and under it the one
 * picked's details
 *
 *   GET <server>/v1/books/list?from=<n>&n=128&author=<n>[&sort=title]
 *       LIST|<works>|<from>, then W|id|title|author each: a window of the library (as many as fit in LIST_MAX), with
 *       W|0|Earlier works...|<from> before it and W|0|More works...|<from> after it when there are more
 *   GET <server>/v1/books/list?n=40&ids=<id>,..      the shelf's works (10 a request: the URL's room)
 *   GET <server>/v1/books/authors                     the same rows: W|<n>|name|<works>, W|0|All authors first
 *   GET <server>/v1/books/info?id=<id>&w=300&lines=5&font=system
 *       BOOK|id|title|author|year|minutes|source|cover, then S|x|line: the synopsis, laid out by the server in the
 *       system font (up to 5 lines, drawn as they come: ASCII, as the rest of the screen)
 *
 * A work's id is the app's (16 bits: the server's books.app_id). The list is fetched again whenever another is
 * shown (listOk); what the library shows (libTitle, libAuthor, libFrom) is record 0's, so it stays as it was when
 * a book or a cover has been opened from it. Moving the highlight shows the title and author at once; the rest of
 * the details is asked for once the highlight rests (rest_start), so that the arrows go through the list without
 * waiting on the network.
 *
 * The buttons along the bottom, each key's letter underlined: the shelf's Open, Return book, Cover and Library;
 * the library's Add to shelf (Open, if it's there already), Cover and My shelf; the authors' Open and My shelf.
 * Keys: O, RETURN or a double click opens (the library: adds; an author: their works; a window's row: its works),
 * A adds, B or DEL returns the book to the library (asked first: its progress is deleted), C the cover
 * (picture.c), L the library, S the shelf, T the library by title or by author, U its authors; ESC: one author's
 * works or the authors, all the library's; the library, the shelf. The view menu (record 0) does T and U too.
 */

#include <geos.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "fujinet.h"
#include "ui.h"
#include "books.h"

#define SYN_LINES 5         /* the synopsis: in the system font, as the rest of the screen (the server's wrapped it
                               for it: font=system) */
#define SYN_W 300
#define DETAIL_TOP 104
#define SYN_Y 136           /* its first baseline */
#define SYN_STEP 10
#define COL_AUTHOR 190      /* the list's columns: (a mark: on the shelf,) title, author (, how far read) */
#define COL_READ 274
#define BAR_TOP (194 - 12)  /* the buttons and a message: win.bot - 12 */
#define BTN_MAX 4

static struct window listArea = { 33, 102, 8, 311 };
static ui_list list;
static unsigned char nworks, nshown, toBook;
static unsigned char shown[WORKS_MAX];  /* the list's rows: works (WORKS) */
static unsigned infoId;                 /* the work in INFO, 0: none */
static char *info[8], *syn[SYN_LINES];
static const char *btn[BTN_MAX];       /* the buttons: their labels (the key's letter underlined), their actions */
static char act[BTN_MAX];
static unsigned btnX[BTN_MAX + 1];
static unsigned char nbtn, said;       /* (said: a message is by the buttons) */
static const char *hinted;             /* the details pane's hint, while it shows one (drawn once for its rows) */

static unsigned workId(unsigned char n)
{
    return atoi(WORKS[shown[n]]);
}

static char *workTitle(unsigned char n)
{
    char *s = WORKS[shown[n]];
    return s + strlen(s) + 1;
}

static char *workAuthor(unsigned char n)
{
    char *s = workTitle(n);
    return s + strlen(s) + 1;
}

static unsigned char onShelf(unsigned char n)
{
    return shelf_find(workId(n));
}

/* how far a work on the shelf is read, into row */
static void progress(unsigned char s, unsigned char longer)
{
    if (!shelf[s].page)
        strcpy(row, longer ? "not started" : "new");
    else if (longer)
        sprintf(row, "page %u of %u", shelf[s].page, shelf[s].pages);
    else
        sprintf(row, "%u%%", (unsigned)(((unsigned long)shelf[s].page * 100 + shelf[s].pages - 1) / shelf[s].pages));
}

static void drawRow(unsigned char n, unsigned char y, unsigned left, unsigned right)
{
    unsigned char s;
    if (view == VIEW_AUTHORS) {             /* an author, how many works */
        ui_text_fit(workTitle(n), y, left + 8, COL_AUTHOR - 14 - left);
        ui_text(workAuthor(n), y, right - ui_width(workAuthor(n)));
        return;
    }
    if (!workId(n)) {                       /* the window's earlier or more works */
        PutString(CBOLDON, 0, 0);
        ui_text(workTitle(n), y, left + 8);
        PutString(CPLAINTEXT, 0, 0);
        return;
    }
    s = onShelf(n);
    if (view == VIEW_LIBRARY) {
        if (s != 0xff) {                    /* on the shelf: a mark */
            SetPattern(1);
            ui_rect(y - 5, y - 2, left, left + 3);
            Rectangle();
        }
        left += 8;
    } else {
        progress(s, 0);
        ui_text(row, y, right - ui_width(row));
        right = COL_READ - 4;
    }
    ui_text_fit(workTitle(n), y, left, COL_AUTHOR - 6 - left);
    ui_text_fit(workAuthor(n), y, COL_AUTHOR, right - COL_AUTHOR);
}

/* a message at the right of the buttons */
static void say(const char *s)
{
    SetPattern(0);
    ui_rect(BAR_TOP, win.bot - 1, btnX[nbtn], win.right - 1);
    Rectangle();
    ui_text_fit(s, win.bot - 4, btnX[nbtn] + 4, win.right - 4 - btnX[nbtn] - 4);
    said = 1;
}

/* the buttons, drawn again only when they're others (moving through the list: Add to shelf or Open, a Cover or
   none) or a message is to go, unless all is (force) */
static void buttons(unsigned char force)
{
    unsigned x = win.left + 6, w;
    unsigned char i, was = nbtn;
    char before[BTN_MAX];

    memcpy(before, act, BTN_MAX);
    nbtn = 0;
    if (view == VIEW_AUTHORS) {
        act[nbtn] = 'O';
        btn[nbtn++] = CULINEON "O" CULINEOFF "pen";
    } else if (nshown) {
        if (view == VIEW_SHELF || (list.sel != 0xff && (!workId(list.sel) || onShelf(list.sel) != 0xff))) {
            act[nbtn] = 'O';
            btn[nbtn++] = CULINEON "O" CULINEOFF "pen";
        } else {
            act[nbtn] = 'A';
            btn[nbtn++] = CULINEON "A" CULINEOFF "dd to shelf";
        }
        if (view == VIEW_SHELF) {
            act[nbtn] = 'B';
            btn[nbtn++] = "Return " CULINEON "b" CULINEOFF "ook";
        }
        if (list.sel == 0xff || workId(list.sel)) {
            act[nbtn] = 'C';
            btn[nbtn++] = CULINEON "C" CULINEOFF "over";
        }
    }
    if (view == VIEW_SHELF) {
        act[nbtn] = 'L';
        btn[nbtn++] = CULINEON "L" CULINEOFF "ibrary";
    } else {
        act[nbtn] = 'S';
        btn[nbtn++] = "My " CULINEON "s" CULINEOFF "helf";
    }
    if (!force && !said && nbtn == was && !strncmp(before, act, nbtn))  /* (letters: strncmp, record 0 has it) */
        return;
    said = 0;
    SetPattern(0);
    ui_rect(BAR_TOP, win.bot - 1, win.left + 1, win.right - 1);
    Rectangle();
    for (i = 0; i < nbtn; ++i) {
        w = ui_width(btn[i]) + 12;
        btnX[i] = x;
        ui_rect(BAR_TOP, win.bot - 2, x, x + w);
        FrameRectangle(0xff);
        ui_text(btn[i], win.bot - 5, x + 6);
        x += w + 6;
    }
    btnX[nbtn] = x;
}

/* the details of the list's row n: what the list has at once, the rest when it's come (infoId) */
static void details(unsigned char n)
{
    unsigned char i, s;
    unsigned w = SYN_W;
    char *t;

    const char *hint = n >= nshown ? 0 : view == VIEW_AUTHORS ? "RETURN or Open shows their works;  ESC: all of them."
                       : workId(n) ? 0 : "RETURN or Open shows them.";

    if (hint && hint == hinted)             /* (another author: the same hint, as it is) */
        return;
    hinted = hint;
    SetPattern(0);
    ui_rect(DETAIL_TOP, BAR_TOP - 2, win.left + 1, win.right - 1);
    Rectangle();
    ui_rect(DETAIL_TOP, DETAIL_TOP, win.left + 4, win.right - 4);
    FrameRectangle(0xff);
    if (n >= nshown) {
        if (view == VIEW_SHELF) {
            ui_text("Your shelf is empty.", DETAIL_TOP + 21, TEXT_X);
            ui_text("Visit the library (L, or the Library button) to check out a book.", DETAIL_TOP + 33, TEXT_X);
        }
        return;
    }
    if (hint) {
        ui_text(hint, DETAIL_TOP + 21, TEXT_X);
        return;
    }
    s = onShelf(n);
    if (view == VIEW_SHELF && s != 0xff) {
        progress(s, 1);
        w -= ui_width(row) + 12;
        ui_text(row, DETAIL_TOP + 10, TEXT_X + SYN_W - ui_width(row));
    }
    PutString(CBOLDON, 0, 0);
    ui_text_fit(infoId == workId(n) ? info[2] : workTitle(n), DETAIL_TOP + 10, TEXT_X, w);
    PutString(CPLAINTEXT, 0, 0);
    if (infoId != workId(n)) {
        ui_text_fit(workAuthor(n), DETAIL_TOP + 21, TEXT_X, SYN_W);
        rest_start();
        return;
    }
    strcpy(row, info[3]);
    if (*info[4])
        sprintf(row + strlen(row), ", %s", info[4]);
    sprintf(row + strlen(row), "  -  %s min", info[5]);
    if (*info[6])
        sprintf(row + strlen(row), "  -  %s", info[6]);
    ui_text_fit(row, DETAIL_TOP + 21, TEXT_X, SYN_W);
    for (i = 0; i < SYN_LINES && syn[i]; ++i) {
        t = strchr(syn[i], '|');
        ui_text(t ? t + 1 : syn[i], SYN_Y + i * SYN_STEP, TEXT_X + atoi(syn[i]));
    }
}

/* the highlight rested: the picked work's details from the server */
static void rested(void)
{
    char *p, *nl;
    unsigned id;
    unsigned char s = 0;

    if (list.sel == 0xff || list.sel >= nshown || view == VIEW_AUTHORS)
        return;
    id = workId(list.sel);
    if (!id || id == infoId)
        return;
    sprintf(url, "%s/v1/books/info?id=%u&w=%u&lines=%u&font=system", server, id, SYN_W, SYN_LINES);
    if (http_get(url, INFO, INFO_MAX) < 0) {
        say("Can't get its details.");
        return;
    }
    memset(syn, 0, sizeof(syn));
    for (p = INFO; p && *p; p = nl) {
        nl = strchr(p, '\n');
        if (nl)
            *nl++ = 0;
        if (!strncmp(p, "BOOK|", 5)) {
            s = split(p, info, 8);
            if (s < 7)
                return;
            if (s < 8)
                info[7] = "";               /* (no cover) */
            s = 0;
        } else if (!strncmp(p, "S|", 2) && s < SYN_LINES) {
            syn[s++] = p + 2;
        } else if (!strncmp(p, "ERR|", 4)) {
            say(p + 4);
            return;
        }
    }
    infoId = id;
    details(list.sel);
}

/* the rest timer ran out: the details, unless a key is waiting (KEYPRESS_BIT: it first, the details once the
   highlight rests again) */
static void restedNow(void)
{
    if (pressFlag & 0x80)
        rest_start();
    else
        rested();
}

static void picked(unsigned char n)
{
    if (n == 0xff)
        return;
    pick = n;
    buttons(0);                             /* (Add to shelf or Open; a message gone) */
    details(n);
}

/* the view's list into BUF, a pointer to each row in WORKS: the shelf's works, a window of the library's (as it's
   sorted, all or one author's), or its authors */
static unsigned char fetch(void)
{
    char *p, *nl;
    unsigned char bars, s = 0;
    unsigned used = 0;
    int got;

    nworks = 0;
    infoId = 0;
    *BUF = 0;
    do {                                    /* (the shelf: 10 works a request, the URL's room; their answers
                                               one after another) */
        if (view == VIEW_AUTHORS) {
            sprintf(url, "%s/v1/books/authors", server);
        } else if (view == VIEW_LIBRARY) {
            sprintf(url, "%s/v1/books/list?from=%u&n=%u&author=%u%s", server, libFrom, WORKS_MAX, libAuthor,
                    libTitle ? "&sort=title" : "");
        } else {
            if (s >= shelved)
                break;
            sprintf(url, "%s/v1/books/list?n=%u&ids=", server, SHELF_MAX);
            for (bars = 0; bars < 10 && s < shelved; ++bars, ++s)
                sprintf(url + strlen(url), "%u,", shelf[s].id);
        }
        got = http_get(url, BUF + used, LIST_MAX - used);
        if (got < 0) {
            ui_status(&win, "");
            ui_net_error("Can't get the library.", server);
            return 0;
        }
        used += got;
    } while (view == VIEW_SHELF);
    for (p = BUF; p && *p; p = nl) {
        nl = strchr(p, '\n');
        if (nl)
            *nl++ = 0;
        if (!strncmp(p, "W|", 2) && nworks < WORKS_MAX) {
            WORKS[nworks] = p + 2;
            for (bars = 0, p += 2; *p; ++p)
                if (*p == '|') {
                    *p = 0;
                    ++bars;
                }
            if (bars == 2)                  /* (a line cut short at the end: left out) */
                ++nworks;
        } else if (!strncmp(p, "ERR|", 4)) {
            ui_message("The server says:", p + 4);
        }
    }
    listOk = 1;
    return 1;
}

static void readBook(unsigned char n)
{
    unsigned char s = onShelf(n);
    if (s == 0xff)
        return;
    bookId = shelf[s].id;
    strncpy(bookTitle, workTitle(n), sizeof(bookTitle) - 1);
    bookTitle[sizeof(bookTitle) - 1] = 0;
    page = shelf[s].page;
    bookPos = shelf[s].pos;
    want = SCR_PAGE;
}

static void add(unsigned char n)
{
    if (onShelf(n) != 0xff) {
        readBook(n);
        return;
    }
    if (shelved >= SHELF_MAX) {
        say("The shelf is full: return a book first.");
        return;
    }
    shelf[shelved].id = workId(n);
    shelf[shelved].page = shelf[shelved].pages = 0;
    shelf[shelved].pos = 0;
    ++shelved;
    shelf_save();
    ui_list_draw(&list);                    /* (its mark) */
    buttons(1);
    say("It's on your shelf now.");
}

/* the book returned to the library: off the shelf, its place forgotten (asked first: GEOS's Yes/No dialog, with a
   third line, where the place is) */
static const dlgBoxStr giveBackBox = {
    DB_DEFPOS(1),
    DB_TXTSTR(TXT_LN_X, TXT_LN_1_Y, "Return this book to the library?"),
    DB_TXTSTR(TXT_LN_X, TXT_LN_2_Y, "Your reading progress will be deleted"),
    DB_TXTSTR(TXT_LN_X, TXT_LN_3_Y, row),
    DB_ICON(YES, DBI_X_0, DBI_Y_2),
    DB_ICON(NO, DBI_X_2, DBI_Y_2),
    DB_END
};

static void giveBack(unsigned char n)
{
    unsigned char s = onShelf(n);
    if (s == 0xff)
        return;
    *row = 0;
    if (shelf[s].page)
        sprintf(row, "(you're on page %u of %u).", shelf[s].page, shelf[s].pages);
    if (DoDlgBox(&giveBackBox) == YES) {
        shelf[s] = shelf[--shelved];
        shelf_save();
        if (pick && pick >= nshown - 1)
            --pick;
    }
    want = SCR_LIST;                        /* (all of it again: the dialog was over it) */
}

/* a work's cover, on a screen of its own (SCR_PICTURE): its id comes with the details (fetched now if they
   haven't come yet) */
static void cover(unsigned char n)
{
    if (infoId != workId(n))
        rested();
    if (infoId != workId(n))
        return;
    if (!*info[7]) {
        say("There's no cover for this one.");
        return;
    }
    strncpy(picId, info[7], sizeof(picId) - 1);
    strncpy(picCaption, info[2], sizeof(picCaption) - 1);
    picFrom = SCR_LIST;
    want = SCR_PICTURE;
}

/* another list: view's (the library as libTitle, libAuthor and libFrom say), the row picked */
static void show(unsigned char v, unsigned char p)
{
    view = v;
    pick = p;
    listOk = 0;
    want = SCR_LIST;
}

static void toView(unsigned char v)
{
    if (view != v)
        show(v, 0);
}

static void opened(unsigned char n)
{
    if (n == 0xff || n >= nshown)
        return;
    pick = n;
    if (view == VIEW_AUTHORS) {             /* the author's works (0: all) */
        libAuthor = workId(n);
        libFrom = 0;
        show(VIEW_LIBRARY, 0);
    } else if (!workId(n)) {                /* the window's earlier works (their last picked) or more */
        libFrom = atoi(workAuthor(n));
        show(VIEW_LIBRARY, n ? 0 : 0xfe);
    } else if (view == VIEW_LIBRARY) {
        add(n);
    } else {
        readBook(n);
    }
}

static void action(char a)
{
    if (a == 'L')
        toView(VIEW_LIBRARY);
    else if (a == 'S')
        toView(VIEW_SHELF);
    else if (a == 'T') {
        libTitle ^= 1;
        libFrom = 0;
        show(VIEW_LIBRARY, 0);
    } else if (a == 'U')
        show(VIEW_AUTHORS, libAuthor);
    else if (list.sel != 0xff) {
        if (a == 'O' || a == 'A')
            opened(list.sel);
        else if (a == 'C')
            cover(list.sel);
        else if (a == 'B')
            giveBack(list.sel);
    }
}

/* row n picked, the list's rows shown from top */
static void showRow(unsigned char n, unsigned char top)
{
    list.top = top;
    list.sel = n;
    ui_list_draw(&list);
    picked(n);
}

/* SHIFT CTRL down or up: the next page or the one before, its first row picked (the last page: its last row; the
   first: its first) */
static void turn(unsigned char down)
{
    unsigned char t = list.top;
    if (!nshown)
        return;
    if (!down)
        t = t >= list.rows ? t - list.rows : 0;
    else if (t + list.rows < nshown)
        t += list.rows;
    showRow(down && t == list.top ? nshown - 1 : t, t);
}

/* OPTION and a letter (c: 0 for A): the first work or author it starts (the server's J line, after LIST: their
   places in the whole list, by title or by the author's last name), on the top row; one outside the library's
   window: the window from it */
static void jump(unsigned char c)
{
    char *p = BUF + strlen(BUF) + 1;
    unsigned pos, start, total;
    unsigned char before, works;

    if (view == VIEW_SHELF || strncmp(BUF, "LIST|", 5) || strncmp(p, "J|", 2))
        return;
    total = atoi(BUF + 5);
    start = atoi(strchr(BUF + 5, '|') + 1);
    do
        p = strchr(p, '|') + 1;
    while (c--);
    pos = atoi(p);
    if (pos >= total)                       /* (none that late: the last) */
        pos = total - 1;
    before = view == VIEW_AUTHORS || start; /* (the row before them: all authors, or the earlier works) */
    works = nshown - before - (nshown && !workId(nshown - 1) && nshown - 1 >= before);
    if (pos >= start && pos - start < works) {
        before += pos - start;
        showRow(before, before);
    } else {
        libFrom = pos;
        show(VIEW_LIBRARY, pos ? 1 : 0);
    }
}

static unsigned char key(char k)
{
    if (ui_list_key(&list, k))
        return 1;
    if (k == '|' || k == '_') {             /* (SHIFT CTRL down, up) */
        turn(k == '|');
        return 1;
    }
    if (k & 0x80) {                         /* OPTION and a letter (GEOS's shortcut: its top bit) */
        k = (k & 0x7f) | 0x20;
        if (k >= 'a' && k <= 'z')
            jump(k - 'a');
        return 1;
    }
    if (k >= 'a' && k <= 'z')
        k -= 'a' - 'A';
    if (k == KEY_DELETE || k == 8)
        k = 'B';
    if (UI_KEY_BACK(k)) {                   /* the authors, or one author's works: all the library's again */
        if (view == VIEW_AUTHORS || (view == VIEW_LIBRARY && libAuthor)) {
            libAuthor = 0;
            libFrom = 0;
            show(VIEW_LIBRARY, 0);
            return 1;
        }
        k = 'S';
    }
    if ((k == 'A' && view != VIEW_LIBRARY) || (k == 'B' && view != VIEW_SHELF)
        || (k == 'C' && view == VIEW_AUTHORS) || !strchr("OABCLSTU", k))
        return 0;
    action(k);
    return 1;
}

static unsigned char click(void)
{
    unsigned char i;
    if (mouseYPos >= BAR_TOP) {
        for (i = 0; i < nbtn; ++i)
            if (mouseXPos >= btnX[i] && mouseXPos < btnX[i + 1] - 6) {
                action(act[i]);
                return 1;
            }
        return 0;
    }
    return ui_list_click(&list);
}

/* the screen, from the list in BUF */
static void draw(void)
{
    unsigned char i;

    nshown = 0;
    for (i = 0; i < nworks; ++i) {
        shown[nshown] = i;
        if (view != VIEW_SHELF || onShelf(nshown) != 0xff)
            ++nshown;
    }
    for (i = 0; toBook && i < nshown; ++i)  /* back from a book: it, if it's here */
        if (workId(i) == bookId)
            pick = i;
    toBook = 0;
    ui_list_init(&list, &listArea);
    list.draw = drawRow;
    list.picked = picked;
    list.opened = opened;
    list.count = nshown;
    list.sel = nshown ? (pick < nshown ? pick : pick == 0xfe ? nshown - 1 : 0) : 0xff;
    if (list.sel != 0xff && list.sel >= list.rows)
        list.top = list.sel - list.rows + 1;
    ui_list_draw(&list);
    said = 0;
    hinted = 0;
    buttons(1);
    details(list.sel);
}

void list_open(void)
{
    screenKey = key;
    screenClick = click;
    restVector = restedNow;
    /* the page screen whitened everything under the menu: give back the desktop's pattern */
    SetPattern(2);
    ui_rect(UI_MENU_H + 1, 199, 0, 319);
    Rectangle();
    ui_window(&win, view == VIEW_SHELF ? "My Shelf" : "The Library");
    if (!listOk) {                          /* (the first time, or back from a book) */
        ui_status(&win, view == VIEW_SHELF ? "Getting your shelf..." : "Getting the library...");
        if (!fetch())
            return;
        toBook = cameFrom == SCR_PAGE;      /* (back from a cover: the work it's of stays picked) */
    }
    if (view != VIEW_SHELF) {               /* the library's title says what it shows */
        strcpy(row, "The Library");
        if (view == VIEW_AUTHORS)
            strcat(row, ": authors");
        else if (libAuthor && nworks && workId(0))
            sprintf(row + strlen(row), ": %s", workAuthor(0));
        else if (libTitle)
            strcat(row, ": by title");
        ui_window(&win, row);
    }
    draw();
}
