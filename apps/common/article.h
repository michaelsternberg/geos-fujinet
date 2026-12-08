/*
 * FujiNet for GEOS: a story's page (Headlines' story, a feed reader's post): its headline, when, its text and
 * below them its picture from the apps' server (server/geosnet/picture.py), in a window's area that scrolls
 * (a scroll bar at the right, cursor up and down) when they don't fit.
 *
 * The picture is loaded as the page opens or, with load 0 (the pictures setting off), at a click on the "Show
 * picture" button where it goes. It's the server's: the program names it by the id the server gave in its list
 * (never a URL), and gives the memory it may go in; when the server says it needs more (BIG), room() is asked
 * for more: the program may free memory it uses (its list, to be fetched again) after copying the page's texts.
 *
 * One page at a time: the program sets ui_page's first fields, then calls ui_article_open().
 */

#ifndef ARTICLE_H
#define ARTICLE_H

#include <geos.h>

#define ARTICLE_PIC_W 288           /* the most pixels a picture has: the page's width */
#define ARTICLE_PIC_H 190           /* and lines (the page scrolls) */
#define ARTICLE_PIC_BYTES 4800      /* and memory: room() must find this much, and a few bytes more */

typedef struct {
    struct window area;             /* the page: the window's inside (the scroll bar in its right 11 pixels) */
    const char *title, *when, *text;
    const char *picId;              /* the server's id of its picture, "" for none */
    char *buf;                      /* where the picture may go, max bytes */
    unsigned max;
    /* more room for a picture that needs `need` bytes: the program's free memory (*max its size), or 0 for none */
    char *(*room)(unsigned need, unsigned *max);
} ui_article;

extern ui_article ui_page;

/* draw the page from its top; load: its picture too (the button otherwise) */
void ui_article_open(unsigned char load);
/* call from otherPressVec: returns 1 if the click was the page's (its scroll bar, its picture button) */
unsigned char ui_article_click(void);
/* call from keyVector: cursor up/down scroll; returns 1 if used */
unsigned char ui_article_key(char key);

#endif
