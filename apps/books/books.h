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
 *   record 9  options.c: the options menu's choices (the reading font, the colours), kept in "Books Prefs"
 *   record 10 sansfont.c: the sans serif reading font (Lucida Sans: tools/mkbookfont.py), data only
 * Records 1, 2 and 4 to 9 take turns in the overlay area (books.grc's overlaysize, below $6200). Only record 0 loads a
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

#define VIEW_SHELF 0        /* SCR_LIST's lists: the shelf, the library (by author or title, all or one author's),
                               the library's authors */
#define VIEW_LIBRARY 1
#define VIEW_AUTHORS 2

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
#define REC_OPTIONS 9
#define REC_SANS 10

/* the options, the "Books Prefs" file: read as the program starts, written when one changes (version: another
   file's, or an older layout's, is left alone and the defaults used) */
#define FONT_SYSTEM 0       /* GEOS's own, with the language's letters (FujiNet Fonts' record, if it's on the disk) */
#define FONT_SERIF 1        /* New Century Schoolbook (record 3) */
#define FONT_SANS 2         /* sans serif (record 10) */
#define OPTIONS_VERSION 2
struct options {
    unsigned char version, font, tint, dark;
};
extern struct options opts;
extern char progname[17];
extern char lang[3];                    /* FujiNet Prefs' language */
extern unsigned char langNo;            /* its record in FujiNet Fonts, 0xff: none */
/* the reading font's (options.c): its lines on the page, their step, its baseline; drawn in the system font
   (fontPlain: FujiNet Fonts isn't on the disk); the server's name for it ("book", "sans", "system&lang=de") */
extern unsigned char textLines, textStep, textBase, fontPlain;
extern char fontArg[16];
extern struct menu fontMenu, colourMenu;  /* the options menu's: the fonts, the colours (tints, then dark mode) */
#define OPTION_TINT 3       /* option_pick's choices: the fonts 0-2, the tints 3-7, dark mode 8 */
/* record 9's: the options read (or the defaults) and used, as the program starts; choice n made (OPTION_TINT on: the colours menu's)
   (1: the font changed) */
void options_start(void);
unsigned char option_pick(unsigned char n);

/* the page's text: TEXT_W pixels from TEXT_X, LINES lines STEP apart, the first baseline TEXT_Y (the server lays
   them out for these and the font: w=, lines=, font=) */
#define TEXT_X 10
#define TEXT_W 300
#define LINES textLines
#define STEP textStep
#define TEXT_TOP 31
#define TEXT_Y (TEXT_TOP + textBase)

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
extern unsigned char view;              /* SCR_LIST's list: VIEW_SHELF, VIEW_LIBRARY or VIEW_AUTHORS */
extern unsigned char libTitle, libAuthor;   /* the library: by title (or author); one author's (their number in
                                           the server's list), 0: all */
extern unsigned libFrom;                /* the library's window: its first work (the server's: about 100 at once) */
extern unsigned char pick;              /* the list's row picked */
extern unsigned char listOk;            /* the list (view's) is in BUF (the page and picture screens clear it) */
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
   a second and a half (GEOS's process 0: 90 jiffies), so that tapping through a list doesn't wait on the network */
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
