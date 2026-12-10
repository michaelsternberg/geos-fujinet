/*
 * FujiNet Books for GEOS: Project Gutenberg's classic science fiction and fantasy, laid out by the apps' server as
 * pages of the app's own font (server/geosnet/books.py: /v1/books/...): the app only draws their lines
 *
 * A VLIR program, one screen per record:
 *   record 0  books.c: the menus, the events, the colours, FujiNet and the server
 *   record 1  lists.c: the shelf (the works checked out, with how far they're read) or the library (all the
 *             server's works), a list and the one picked's details under it
 *   record 2  page.c: a work's page, a screen of it at a time
 *   record 3  bookfont.c: the reading font (New Century Schoolbook: tools/mkbookfont.py), data only
 *   record 4  start.c: what's done once as the program starts (the settings: the server's address)
 *   record 5  help.c: the keys, a dialog over the screen (whose record is loaded again after it)
 *   record 6  picture.c: a picture (a page's, or a work's cover) as wide as the screen, panned up and down
 *   record 7  contents.c: the book's chapters and their pages; going to one, or to a page asked for
 *   record 8  marks.c: the book's bookmarks (the "Book Marks" file), going to one, marking the page
 * Records 1, 2 and 4 to 8 take turns in the overlay area (books.grc's overlaysize, below $6200). Only record 0 loads a
 * record: a screen that wants another sets `want` and returns, and record 0 loads it after the event (the
 * Reader's way, apps/reader/reader.h).
 *
 * FREE_RAM (books.cfg): the C stack $6200-$63FF, the downloads (BUF) $6400-$79FF: the library's list, the details
 * of the work picked and room for a file's header block while it's saved (below); or the page shown and the next
 * one, fetched while the first is read. The reading font: record 3, read to FONT_AT ($7A00,
 * past FREE_RAM into FONT_RAM: no language fonts here) as the program starts; a printer driver would load over it
 * (it's read again after printing, when there's printing).
 */

#ifndef BOOKS_H
#define BOOKS_H

#include <geos.h>
#include "ui.h"

#define VERSION "0.1"

#define SCR_LIST 1          /* the screens: their records */
#define SCR_PAGE 2

#define VIEW_SHELF 0        /* SCR_LIST's two lists */
#define VIEW_LIBRARY 1

#define BUF ((char *)0x6400)
#define BUF_SIZE 0x1600
#define PAGE_MAX 0x0a80     /* a page's answer (under 900 bytes so far): two in BUF, then HDR */
/* SCR_LIST's BUF: the library's list (W|id|title|author lines, the server's, cut in place), a pointer to each
   line, the picked work's details (/v1/books/info), a header block for save_data */
#define LIST_MAX 0x1200
#define WORKS ((char **)(BUF + 0x1200))
#define WORKS_MAX 128
#define INFO (BUF + 0x1300)
#define INFO_MAX 0x0200
#define HDR ((struct fileheader *)(BUF + 0x1500))  /* (past the page screen's two pages too) */
#define FONT_AT ((char *)0x7a00)    /* the reading font, record 3 (bookfont.c), to $7FFF */
#define FONT_MAX 0x0600
#define SCR_FONT 3
#define REC_START 4
#define REC_HELP 5
#define SCR_PICTURE 6
#define SCR_CONTENTS 7
#define SCR_MARKS 8

/* the page's text: TEXT_W pixels from TEXT_X, LINES lines STEP apart, the first baseline TEXT_Y (the server lays
   them out for these: w=, lines=) */
#define TEXT_X 10
#define TEXT_W 300
#define LINES 13
#define STEP 13
#define TEXT_TOP 31
#define TEXT_Y (TEXT_TOP + 8)   /* (the font's baseline: 8 rows down) */

extern struct window win;
extern unsigned char want;              /* the screen to go to after this event, 0: stay */
extern char url[200], row[80];
extern char server[48];                 /* the apps' server (FujiNet Prefs) */
/* the screen's own keys and clicks (each screen sets them as it opens): 1 if used */
extern unsigned char (*screenKey)(char key);
extern unsigned char (*screenClick)(void);

/* the work being read (lists.c sets it), its page and the page's first character (page.c) */
extern unsigned bookId;
extern char bookTitle[48];
extern unsigned page, pages;
extern unsigned jumpTo;                 /* the page the page screen opens at (the contents'), 0: where it was left */
extern unsigned char markAdd;           /* the bookmarks screen opens by marking the page being read (M) */
extern unsigned long bookPos;
extern unsigned char view;              /* SCR_LIST's list: VIEW_SHELF or VIEW_LIBRARY */
extern unsigned char pick;              /* the list's row picked */
extern unsigned char listOk;            /* the library's list is in BUF (the page and picture screens clear it) */
extern unsigned char cameFrom;          /* the screen before this one */

/* the picture to show (SCR_PICTURE): the server's id for it, its caption, the screen to go back to */
extern char picId[12], picCaption[48];
extern unsigned char picFrom;

/* the shelf: the works checked out, how far each is read; the "Book Shelf" file, read as the program starts and
   written when it changes (a work added or taken off; its place, after reading) */
#define SHELF_MAX 40
#define SHELF_NAME "Book Shelf"
struct shelved {
    unsigned id, page, pages;
    unsigned long pos;
};
extern struct shelved shelf[SHELF_MAX];
extern unsigned char shelved;
unsigned char shelf_find(unsigned id);  /* its place on the shelf, 0xff: not there */
void shelf_save(void);                  /* writes the file (its header block made at HDR) */

/* a pause while the highlight rests: after rest_start, the screen's restVector once the user stopped for about
   half a second (GEOS's process 0) */
extern void (*restVector)(void);
void rest_start(void);
/* reading: after pause_start (a page shown), the place is saved once the page has been read for about a minute
   (GEOS's process 1), so that switching the Atari off loses no more than that, and turning isn't held up */
void pause_start(void);

unsigned char split(char *line, char **f, unsigned char max);
/* the reading font (record 3's, at FONT_AT) for the text below; UseSystemFont() after */
void book_font(void);

void __fastcall__ screen_colors(unsigned char bg, unsigned char fg);    /* colors.s */

/* the screens' entries, each in its record */
void list_open(void);
void page_open(void);
void picture_open(void);
void contents_open(void);
void marks_open(void);
/* the book menu's "go to page", in the screen's record (page.c's, contents.c's or marks.c's): while it's loaded */
void page_goto(void);
void contents_goto(void);
void marks_goto(void);
void books_start(void);
void help_run(void);

#endif
