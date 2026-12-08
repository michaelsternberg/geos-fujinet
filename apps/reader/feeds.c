/*
 * FujiNet Reader, record 1 (reader.h): the feeds. For now a fixed few of the server's Headlines sources (its id and
 * region); the subscriptions will come from a data file on the disk.
 */

#include <geos.h>
#include <string.h>
#include "ui.h"
#include "reader.h"

#define NFEEDS 6
static const char *const ids[NFEEDS] = { "npr", "bbc", "cbc", "guardian", "arstechnica", "hackaday" };
static const char *const regions[NFEEDS] = { "us", "uk", "ca", "uk", "us", "us" };
static const char *const names[NFEEDS] = { "NPR News", "BBC News", "CBC News", "The Guardian", "Ars Technica",
                                           "Hackaday" };

static const char *item(unsigned char n)
{
    return names[n];
}

static void row_draw(unsigned char n, unsigned char y, unsigned left, unsigned right)
{
    ui_text_fit(names[n], y, left, right - left);
}

static void picked(unsigned char n)
{
    (void)n;
}

static void opened(unsigned char n)
{
    if (n == 0xff)
        return;
    /* another feed: its stories fetched (stories.c) */
    if (strcmp(feedId, ids[n])) {
        nitems = 0;
        storyN = 0;
        list.top = 0;
    }
    strcpy(feedId, ids[n]);
    strcpy(feedRegion, regions[n]);
    strcpy(feedName, names[n]);
    want = SCR_STORIES;
}

void feeds_open(void)
{
    unsigned char i;
    list.item = item;
    list.draw = row_draw;
    list.picked = picked;
    list.opened = opened;
    list.count = NFEEDS;
    list.top = 0;
    list.sel = 0;
    for (i = 0; i < NFEEDS; ++i)
        if (!strcmp(feedId, ids[i]))
            list.sel = i;
    ui_window(&win, "Feeds");
    ui_list_draw(&list);
    ui_status(&win, "RETURN or double-click: the feed's stories");
}
