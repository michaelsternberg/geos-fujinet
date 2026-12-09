/*
 * FujiNet Reader for GEOS: the feeds the user subscribes to, their posts, a post's pages (the apps' server,
 * server/geosnet/reader.py: /v1/reader/...)
 *
 * A VLIR program, one screen per record:
 *   record 0  reader.c: the menus, the events, the list (common/uilist.c), FujiNet and the server, the memory below
 *   record 1  feeds.c: the feeds (the disk's "Reader Feeds", the server's defaults the first time) and their new
 *             posts
 *   record 2  stories.c: a feed's posts, newest first
 *   record 3  post.c: a post's page: its headings, paragraphs and pictures, page by page
 *   record 4  print.c: the post printed;  record 5  help.c: the keys
 * Records 1 to 3 take turns in the overlay area (reader.grc's overlaysize, below $6000). Only record 0 loads a
 * record: a screen that wants another sets `want` and returns, and record 0 loads it after the event. What must
 * outlive its record (the posts while one is read, the counts) is in record 0's memory: the records' code and
 * constants only are theirs (built with --code-name and --rodata-name OVERLAYn).
 *
 * FREE_RAM (reader.cfg): the C stack $6000-$63FF, the downloads (BUF) $6400-$7BFF, the language's font at $7C00.
 * BUF holds one screen's things at a time: the feeds file; or the posts (LIST_MAX), then a post's page
 * (PAGE_MAX), then its picture (which may take the posts' place: they're fetched again on the way back).
 */

#ifndef READER_H
#define READER_H

#include <geos.h>
#include "ui.h"

#define VERSION "0.3"

#define SCR_FEEDS 1         /* the screens: their records */
#define SCR_STORIES 2
#define SCR_POST 3
#define SCR_PRINT 4         /* (not a screen: the post printed, then the post again) */
#define SCR_HELP 5          /* (not a screen: the help menu's keys, over the screen, its record loaded again) */
/* what the file menu's print asked for (print.c) */
#define PRINT_PAGE 1
#define PRINT_POST 2
extern unsigned char printWhat;
/* the post screen's code lines' characters (its cols=, post.c's): the printout's pages are the screen's */
extern unsigned char codeCols;

#define BUF ((char *)0x6400)
#define BUF_SIZE 0x1800
#define LIST_MAX 2600       /* the posts' list, at most */
#define PAGE_MAX 2000       /* a post's page (the server's pages: max=) */
#define FIND_AT (BUF + BUF_SIZE - 320)  /* find's answer (refind): the end of BUF, free while it's asked */

#define MAXITEMS 20

extern struct window win, listArea;
extern ui_list list;
extern unsigned char want;              /* the screen to go to after this event, 0: stay */
extern char url[256], row[74];
/* the screen's own keys and clicks (each screen sets them as it opens: the list's are its record's, not record 0's,
   which has no list code): 1 if used */
extern unsigned char (*screenKey)(char key);
extern unsigned char (*screenClick)(void);

/* the feeds menu's choice for the feeds screen to carry out as it opens (feeds.c): FA_ADD... 0: none (show) */
#define FA_ADD 1
#define FA_RENAME 2
#define FA_REMOVE 3
extern unsigned char feedAction;

/* the feed being read (feeds.c sets it) */
/* (feedUrl: for refind() only; a longer address than 159 is too long for its request, FujiNet's 256 characters) */
extern char feedId[9], feedLang[3], feedName[41], feedUrl[160];
/* the feed's newest post read before it was opened (feeds.c): the posts after it new (stories.c, bold) */
extern char seenKey[7];
/* the post being read, its page and where in it (post.c), kept while the feed's posts are seen, and on the disk
   with the feed (feeds.c: its line's place, "<key>.<page>.<off>"; a feed opened: postKey the place as saved, page
   0, until the posts' screen reads it) */
extern char postKey[20];
extern unsigned char page;
extern unsigned postOff;

/* its posts (stories.c), in BUF, kept while one is read: dropped when a picture took their memory */
extern unsigned char nitems, dropped, storyN;
extern unsigned used;
extern char *title[MAXITEMS], *when[MAXITEMS], *itemKey[MAXITEMS], *size[MAXITEMS];

unsigned char split(char *line, char **f, unsigned char max);
/* the settings for a request: region, dates, the feed's language (and its letters, when its font is on the disk) */
const char *query(void);
/* the server didn't know the feed's id (UNKNOWN): it's told the feed's address again (find); 1 if it took it */
unsigned char refind(const char *id, const char *address);

/* the screens' entries, each in its record */
void feeds_open(void);
void stories_open(void);
void post_open(void);
void print_run(void);
void help_run(void);

#endif
