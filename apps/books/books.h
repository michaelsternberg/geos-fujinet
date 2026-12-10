/*
 * FujiNet Books for GEOS: Project Gutenberg's classic science fiction and fantasy, laid out by the apps' server as
 * pages of the app's own font (server/geosnet/books.py: /v1/books/...): the app only draws their lines
 *
 * A VLIR program, one screen per record:
 *   record 0  books.c: the menus, the events, the colours, FujiNet and the server
 *   record 1  catalog.c: the shelf's works, a list, and the one picked's details under it
 *   record 2  page.c: a work's page, a screen of it at a time
 *   record 3  bookfont.c: the reading font (New Century Schoolbook: tools/mkbookfont.py), data only
 * Records 1 and 2 take turns in the overlay area (books.grc's overlaysize, below $6200). Only record 0 loads a
 * record: a screen that wants another sets `want` and returns, and record 0 loads it after the event (the
 * Reader's way, apps/reader/reader.h).
 *
 * FREE_RAM (books.cfg): the C stack $6200-$63FF, the downloads (BUF) $6400-$79FF: the catalog's list; or the page
 * shown and the next one, fetched while the first is read. The reading font: record 3, read to FONT_AT ($7A00,
 * past FREE_RAM into FONT_RAM: no language fonts here) as the program starts; a printer driver would load over it
 * (it's read again after printing, when there's printing).
 */

#ifndef BOOKS_H
#define BOOKS_H

#include <geos.h>
#include "ui.h"

#define VERSION "0.1"

#define SCR_CATALOG 1       /* the screens: their records */
#define SCR_PAGE 2

#define BUF ((char *)0x6400)
#define BUF_SIZE 0x1600
#define PAGE_MAX 0x0b00     /* a page's answer: two in BUF */
#define FONT_AT ((char *)0x7a00)    /* the reading font, record 3 (bookfont.c), to $7FFF */
#define FONT_MAX 0x0600
#define SCR_FONT 3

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
/* the screen's own keys and clicks (each screen sets them as it opens): 1 if used */
extern unsigned char (*screenKey)(char key);
extern unsigned char (*screenClick)(void);

/* the work being read (catalog.c sets it), its page (page.c) */
extern unsigned bookId;
extern char bookTitle[48];
extern unsigned page, pages;
extern unsigned char pick;              /* the catalog's work picked */

unsigned char split(char *line, char **f, unsigned char max);
/* the reading font (record 3's, at FONT_AT) for the text below; UseSystemFont() after */
void book_font(void);

void __fastcall__ screen_colors(unsigned char bg, unsigned char fg);    /* colors.s */

/* the screens' entries, each in its record */
void catalog_open(void);
void page_open(void);

#endif
