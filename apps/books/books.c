/*
 * FujiNet Books for GEOS, record 0 (books.h): the menus, the events, the colours, the shelf's file, loading the
 * screens' records
 */

#include <geos.h>
#include <string.h>
#include <stdio.h>
#include "fujinet.h"
#include "ui.h"
#include "datafile.h"
#include "books.h"
#include "booksres.h"           /* grc65's OVERLAY_ADDR, OVERLAY_SIZE */

struct window win = { 18, 194, 4, 315 };
unsigned char want, pick;
char url[200], row[80], server[48];
unsigned char (*screenKey)(char key);
unsigned char (*screenClick)(void);
unsigned bookId;
char bookTitle[48];
unsigned page, pages;
unsigned long bookPos;
unsigned jumpTo;
unsigned char markAdd;
unsigned char view, listOk, cameFrom, picFrom, libTitle, libAuthor;
unsigned libFrom;
char picId[12], picCaption[48];
struct shelved shelf[SHELF_MAX];
unsigned char shelved;
void (*restVector)(void);

char progname[17];
struct options opts;
char lang[3];
unsigned char langNo, textLines, textStep, textBase, fontPlain;
char fontArg[16];
static unsigned char loaded, screen;
static unsigned char reading;           /* a book opened since the shelf's list was shown: its place to keep */


unsigned char split(char *line, char **f, unsigned char max)
{
    unsigned char n = 0;
    f[n++] = line;
    for (; *line && n < max; ++line)
        if (*line == '|') {
            *line = 0;
            f[n++] = line + 1;
        }
    return n;
}

void book_font(void)
{
    if (fontPlain)
        UseSystemFont();
    else
        LoadCharSet((struct fontdesc *)FONT_AT);
}

unsigned char shelf_find(unsigned id)
{
    unsigned char i;
    for (i = 0; i < shelved; ++i)
        if (shelf[i].id == id)
            return i;
    return 0xff;
}

static void shelf_load(void)
{
    shelved = 0;
    if (FindFile(SHELF_NAME) || ReadFile(&dirEntryBuf.n_block, (char *)shelf, sizeof(shelf)))
        return;
    shelved = (r7 - (unsigned)shelf) / sizeof(struct shelved);
}

void shelf_save(void)
{
    unsigned char err;
    if (screen != SCR_PAGE)                 /* (on a page, quietly: its last row is where the status goes) */
        ui_status(&win, "Saving the shelf...");
    err = save_data(SHELF_NAME, "Book Shelf  V1.0", 0, shelf, shelved * sizeof(struct shelved), HDR);
    if (screen != SCR_PAGE)
        ui_status(&win, "");
    if (err) {
        sprintf(row, "Disk error %u", err);
        ui_message("Can't save the shelf.", row);
    }
}

/* the book read: its place kept on the shelf (written if it moved) */
static void shelf_place(void)
{
    unsigned char i = shelf_find(bookId);
    if (i == 0xff || !page || (shelf[i].page == page && shelf[i].pages == pages))
        return;
    shelf[i].page = page;
    shelf[i].pages = pages;
    shelf[i].pos = bookPos;
    shelf_save();
}

/* GEOS's process 0: the rest timer, 1 the reading pause's (books.h). Once one runs out, it's stopped until it's
   started again. (Jiffies: 60 a second on NTSC, 50 on PAL) */
static void rested(void);
static void paused(void);
static struct process procs[3] = { { (unsigned)rested, 90 }, { (unsigned)paused, 3600 }, { 0, 0 } };

static void rested(void)
{
    FreezeProcess(0);
    if (restVector)
        restVector();
}

void rest_start(void)
{
    RestartProcess(0);
}

static void paused(void)
{
    FreezeProcess(1);
    if (screen == SCR_PAGE)
        shelf_place();
}

void pause_start(void)
{
    RestartProcess(1);
}

/* a record of this program's file to memory */
static unsigned char read_record(unsigned char rec, char *to, unsigned size)
{
    unsigned char err = OpenRecordFile(progname);
    if (!err)
        err = PointRecord(rec);
    if (!err)
        err = ReadRecord(to, size);
    CloseRecordFile();
    if (err) {
        sprintf(row, "Disk error %u", err);
        ui_message(row, progname);
        return 0;
    }
    return 1;
}

/* a screen's record into the overlay area */
static unsigned char load(unsigned char rec)
{
    if (loaded == rec)
        return 1;
    loaded = 0;
    if (!read_record(rec, OVERLAY_ADDR, (unsigned)OVERLAY_SIZE))
        return 0;
    loaded = rec;
    return 1;
}

/* the screens asked for during an event, each opened from here (record 0) */
static void go(void)
{
    unsigned char s;
    while (want) {
        s = want;
        want = 0;
        FreezeProcess(0);
        FreezeProcess(1);
        restVector = 0;
        if (s == SCR_PAGE)
            reading = 1;
        else if (s == SCR_LIST && reading) {    /* (not on the way to a picture and back) */
            shelf_place();
            reading = 0;
        }
        if (!load(s))
            return;
        cameFrom = screen;
        screen = s;
        screenKey = 0;
        screenClick = 0;
        if (s == SCR_LIST)
            list_open();
        else if (s == SCR_PAGE)
            page_open();
        else if (s == SCR_PICTURE)
            picture_open();
        else if (s == SCR_CONTENTS)
            contents_open();
        else
            marks_open();
    }
}

static void otherPress(void)
{
    if (mouseData & 0x80)
        return;
    if (screenClick)
        screenClick();
    go();
}

static void keyPress(void)
{
    char k = keyData;
    if (screenKey && screenKey(k))
        ;
    else if (screen == SCR_PAGE && UI_KEY_BACK(k)) {
        view = VIEW_SHELF;
        want = SCR_LIST;
    }
    go();
}

static void menuInfo(void)
{
    GotoFirstMenu();
    ui_about("FujiNet Books " VERSION, "Classic SF and fantasy, through FujiNet");
}

/* the keys (record 5) over the screen, whose record is loaded again (not opened: it's as it was). The timers wait
   meanwhile: theirs is the screen's code */
static void again(void)
{
    if (!load(screen)) {
        screenKey = 0, screenClick = 0, restVector = 0;
        return;
    }
    RestartProcess(screen == SCR_PAGE ? 1 : 0);    /* (the page's pause again; the list's details if they're due) */
}

static void menuHelp(void)
{
    GotoFirstMenu();
    FreezeProcess(0);
    FreezeProcess(1);
    if (load(REC_HELP))
        help_run();
    again();
}

/* the options' choice n (record 9's, run as help is; OPTION_TINT on: the colours'): a font changes the pages, so a
   screen that shows them is opened again (at the same words) */
static void option(unsigned char n)
{
    GotoFirstMenu();
    FreezeProcess(0);
    FreezeProcess(1);
    if (load(REC_OPTIONS) && option_pick(n) && (screen == SCR_PAGE || screen == SCR_CONTENTS
                                                || screen == SCR_MARKS)) {
        want = screen;
        go();
        return;
    }
    again();
}

static void __fastcall__ menuFont(unsigned char n)     /* GEOS passes the item in A */
{
    option(n);
}

static void __fastcall__ menuColour(unsigned char n)
{
    option(n + OPTION_TINT);
}

static void menuQuit(void)
{
    if (reading)
        shelf_place();
    screen_colors(0x9a, 0x94);              /* (GEOS's own colours again) */
    EnterDeskTop();
}

/* a tint chosen, or "dark mode" (on or off: for every tint, until chosen again) */
/* the book menu: only while a book's open (its page, its contents or its bookmarks) */
static unsigned char bookOpen(void)
{
    GotoFirstMenu();
    if (screen == SCR_PAGE || screen == SCR_CONTENTS || screen == SCR_MARKS)
        return 1;
    ui_message("Open a book on your shelf first.", "");
    return 0;
}

static void menuBook(unsigned char n)
{
    if (bookOpen()) {
        if (n == 0)
            want = SCR_CONTENTS;
        else if (n == 2)
            want = SCR_MARKS;
        else if (n == 3) {
            markAdd = 1;
            want = SCR_MARKS;
        } else if (screen == SCR_PAGE)      /* go to page: its record's */
            page_goto();
        else if (screen == SCR_CONTENTS)
            contents_goto();
        else
            marks_goto();
    }
    go();
}

static void menuView(unsigned char v)
{
    GotoFirstMenu();
    view = v;
    listOk = 0;
    want = SCR_LIST;
    go();
}

/* the view menu's item n: the library by author or by title (from its start), or its authors */
static void __fastcall__ menuSort(unsigned char n)     /* GEOS passes the item in A */
{
    if (n < 2) {
        libTitle = n;
        libFrom = 0;
        menuView(VIEW_LIBRARY);
    } else {
        menuView(VIEW_AUTHORS);
    }
}

static void menuShelf(void)
{
    menuView(VIEW_SHELF);
}

static void menuLibrary(void)
{
    menuView(VIEW_LIBRARY);
}

static struct menu geosMenu = {
    { 0, 0, 0, 0 }, 1 | VERTICAL,
    { { "Books info", MENU_ACTION, menuInfo } }
};

static struct menu fileMenu = {
    { 0, 0, 0, 0 }, 3 | VERTICAL,
    {
        { "my shelf", MENU_ACTION, menuShelf },
        { "visit the library", MENU_ACTION, menuLibrary },
        { "quit", MENU_ACTION, menuQuit },
    }
};

/* the options (record 9's option_pick): the reading font; the tint and dark mode. Each choice in reverse
   (option_mark: its text from the CREV_ON before it, or just after it) */
struct menu fontMenu = {
    { 0, 0, 0, 0 }, 3 | VERTICAL,
    {
        { CREV_ON "GEOS system font" CREV_OFF, MENU_ACTION, (void *)menuFont },
        { CREV_ON "serif" CREV_OFF, MENU_ACTION, (void *)menuFont },
        { CREV_ON "sans serif" CREV_OFF, MENU_ACTION, (void *)menuFont },
    }
};

struct menu colourMenu = {
    { 0, 0, 0, 0 }, 6 | VERTICAL,
    {
        { CREV_ON "GEOS blue" CREV_OFF, MENU_ACTION, (void *)menuColour },
        { CREV_ON "grey" CREV_OFF, MENU_ACTION, (void *)menuColour },
        { CREV_ON "sepia" CREV_OFF, MENU_ACTION, (void *)menuColour },
        { CREV_ON "amber" CREV_OFF, MENU_ACTION, (void *)menuColour },
        { CREV_ON "dark blue" CREV_OFF, MENU_ACTION, (void *)menuColour },
        { CREV_ON "dark mode" CREV_OFF, MENU_ACTION, (void *)menuColour },
    }
};

static struct menu optionMenu = {
    { 0, 0, 0, 0 }, 2 | VERTICAL,
    {
        { "fonts", SUB_MENU, &fontMenu },
        { "colours", SUB_MENU, &colourMenu },
    }
};

static struct menu bookMenu = {
    { 0, 0, 0, 0 }, 4 | VERTICAL,
    {
        { "contents", MENU_ACTION, (void *)menuBook },
        { "go to page", MENU_ACTION, (void *)menuBook },
        { "bookmarks", MENU_ACTION, (void *)menuBook },
        { "mark this page", MENU_ACTION, (void *)menuBook },
    }
};

static struct menu helpMenu = {
    { 0, 0, 0, 0 }, 1 | VERTICAL,
    { { "keys", MENU_ACTION, menuHelp } }
};

static struct menu viewMenu = {
    { 0, 0, 0, 0 }, 3 | VERTICAL,
    {
        { "by author", MENU_ACTION, (void *)menuSort },
        { "by title", MENU_ACTION, (void *)menuSort },
        { "one author...", MENU_ACTION, (void *)menuSort },
    }
};
static struct menu mainMenu = {
    { 0, UI_MENU_H - 1, 0, 0 }, 6 | HORIZONTAL,
    {
        { "geos", SUB_MENU, &geosMenu },
        { "file", SUB_MENU, &fileMenu },
        { "view", SUB_MENU, &viewMenu },
        { "book", SUB_MENU, &bookMenu },
        { "options", SUB_MENU, &optionMenu },
        { "help", SUB_MENU, &helpMenu },
    }
};

void main(int argc, char *argv[])
{
    (void)argc;
    strncpy(progname, argv[0], sizeof(progname) - 1);
    ui_background();
    if (!load(REC_START))
        EnterDeskTop();
    books_start();
    if (!load(REC_OPTIONS))
        EnterDeskTop();
    options_start();                        /* (the colours, the reading font, kept in "Books Prefs") */
    ui_menu(&mainMenu);
    if (!fn_present()) {
        fn_error = FN_NODRIVER;
        ui_error("FujiNet Books talks to FujiNet through");
        EnterDeskTop();
    }
    otherPressVec = otherPress;
    keyVector = keyPress;
    InitProcesses(2, procs);
    FreezeProcess(0);
    FreezeProcess(1);
    shelf_load();
    view = shelved ? VIEW_SHELF : VIEW_LIBRARY;     /* nothing checked out yet: the library */
    want = SCR_LIST;
    go();
    MainLoop();
}
