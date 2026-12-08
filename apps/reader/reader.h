/*
 * FujiNet Reader for GEOS: feeds, a feed's stories, a story (the apps' server, server/geosnet/headlines.py)
 *
 * A VLIR program, one screen per record:
 *   record 0  reader.c: the menus, the events, the list (common/uilist.c), FujiNet and the server, the memory below
 *   record 1  feeds.c: the feeds (for now the server's Headlines sources, a fixed few)
 *   record 2  stories.c: a feed's stories, newest first
 *   record 3  story.c, common/article.c: a story's page, its text and picture
 * Records 1 to 3 take turns in the overlay area (reader.grc's overlaysize, below $6000). Only record 0 loads a
 * record: a screen that wants another sets `want` and returns, and record 0 loads it after the event. What must
 * outlive its record (the stories while one is read) is in record 0's memory: the records' code and constants
 * only are theirs (built with --code-name and --rodata-name OVERLAYn).
 *
 * FREE_RAM (reader.cfg): the C stack $6000-$63FF, the downloads (BUF) $6400-$7BFF, the language's font at $7C00.
 */

#ifndef READER_H
#define READER_H

#include <geos.h>
#include "ui.h"

#define VERSION "0.1"

#define SCR_FEEDS 1         /* the screens: their records */
#define SCR_STORIES 2
#define SCR_STORY 3

/* the server's answer and a story's picture */
#define BUF ((char *)0x6400)
#define BUF_SIZE 0x1800

#define MAXITEMS 20

extern struct window win, listArea;
extern ui_list list;
extern unsigned char want;              /* the screen to go to after this event, 0: stay */
extern char url[256], row[100];

/* the feed being read (feeds.c sets it) */
extern char feedId[16], feedRegion[4], feedName[32];

/* its stories (stories.c), in BUF, kept while one is read: dropped when a picture took their memory */
extern unsigned char nitems, dropped, storyN;
extern unsigned used;
extern char *title[MAXITEMS], *when[MAXITEMS], *summary[MAXITEMS], *picId[MAXITEMS];

unsigned char split(char *line, char **f, unsigned char max);

/* the screens' entries, each in its record */
void feeds_open(void);
void stories_open(void);
void story_open(void);

#endif
