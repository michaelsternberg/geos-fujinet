/*
 * FujiNet Reader, record 2 (reader.h): a feed's posts, newest first
 *
 *   GET <server>/v1/reader/items?id=<id>&n=20&max=..&<query>   FEED|id|name|total|lang,
 *                                                              ITEM|key|title|when|summary|picture|size...
 */

#include <geos.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "fujinet.h"
#include "ui.h"
#include "font.h"
#include "prefs.h"
#include "reader.h"

static unsigned char whenW;

static const char *item(unsigned char n)
{
    return title[n];
}

/* when, the title, and a long post's size at the right ("72K") */
static void row_draw(unsigned char n, unsigned char y, unsigned left, unsigned right)
{
    static char k[8];
    unsigned s = atoi(size[n]), w = 0;
    k[0] = 0;
    if (!strcmp(itemKey[n], postKey) && (page > 1 || postOff))
        sprintf(k, "p%u", page);        /* the post being read: its page */
    else if (s >= 1000)
        sprintf(k, "%uK", (s + 500) / 1000);
    if (k[0])
        w = ui_width(k) + 8;
    ui_text_fit(when[n], y, left, whenW);
    ui_text_fit(title[n], y, left + whenW, right - left - whenW - w);
    if (w)
        ui_text(k, y, right - w + 6);
}

static void picked(unsigned char n)
{
    (void)n;
}

static void opened(unsigned char n)
{
    if (n == 0xff)
        return;
    storyN = n;
    want = SCR_POST;
}

static int get(void)
{
    sprintf(url, "%s/v1/reader/items?id=%s&n=%u&max=%u&sum=0&%s", prefs.server, feedId, MAXITEMS, LIST_MAX - 1,
            query());
    return http_get(url, BUF, LIST_MAX);
}

static void fetch(void)
{
    static char *f[7];
    char *p, *nl;
    int got;
    unsigned char fresh = 1, n;

    nitems = 0;
    dropped = 0;
    used = 0;
    ui_window(&win, feedName);
    ui_status(&win, "Getting the posts...");
    got = get();
    if (got > 0 && !strncmp(BUF, "UNKNOWN|", 8) && refind(feedId, feedUrl))
        got = get();
    if (got < 0) {
        ui_status(&win, "");
        ui_net_error("Can't get the posts.", prefs.server);
        return;
    }
    used = got + 1;
    for (p = BUF; p && *p; p = nl) {
        nl = strchr(p, '\n');
        if (nl)
            *nl++ = 0;
        if (!strncmp(p, "ITEM|", 5) && nitems < MAXITEMS) {
            if (split(p, f, 7) == 7) {
                /* a new post's title bold: the bold code before it, in its key's end; the key a byte earlier */
                if (!strcmp(f[1], seenKey))
                    fresh = 0;
                if (fresh) {
                    n = strlen(f[1]);
                    --f[1];
                    memmove(f[1], f[1] + 1, n);
                    f[1][n] = 0;
                    *--f[2] = BOLDON;
                }
                itemKey[nitems] = f[1];
                title[nitems] = f[2];
                when[nitems] = f[3];
                size[nitems++] = f[6];
            }
        } else if (!strncmp(p, "ERR|", 4) || !strncmp(p, "UNKNOWN|", 8))
            ui_message("The server says:", p[0] == 'E' ? p + 4 : "It doesn't know this feed.");
    }
}

static unsigned char key(char k)
{
    return ui_list_key(&list, k);
}

static unsigned char click(void)
{
    return ui_list_click(&list);
}

void stories_open(void)
{
    unsigned char i, fresh = 0;
    unsigned w;

    screenKey = key;
    screenClick = click;
    /* the feed's place as saved (feeds.c): "<key>.<page>.<scroll>", or none */
    if (!page) {
        char *p = strchr(postKey, '.');
        page = 1;
        postOff = 0;
        if (p) {
            *p++ = 0;
            page = atoi(p);
            p = strchr(p, '.');
            if (p)
                postOff = atoi(p + 1);
        }
    }
    ui_list_init(&list, &listArea);
    font_lang(feedLang);         /* the feed's letters (its language's font, when it's on the disk) */
    /* fetched again when another feed was chosen, or a picture took their memory */
    if (!nitems || dropped) {
        fetch();
        if (storyN >= nitems)
            storyN = 0;
        for (i = 0; i < nitems; ++i)    /* the post being read selected */
            if (!strcmp(itemKey[i], postKey))
                storyN = i;
    }
    list.item = item;
    list.draw = row_draw;
    list.picked = picked;
    list.opened = opened;
    list.count = nitems;
    list.sel = nitems ? storyN : 0xff;
    list.top = 0;
    if (list.sel != 0xff && list.sel >= list.rows)
        list.top = list.sel - list.rows + 1;
    whenW = 0;
    for (i = 0; i < nitems; ++i) {
        if (title[i][0] == BOLDON)
            ++fresh;
        w = ui_width(when[i]);
        if (w > whenW)
            whenW = (unsigned char)w;
    }
    if (whenW)
        whenW += 8;
    ui_window(&win, feedName);
    ui_list_draw(&list);
    sprintf(row, fresh ? "%u posts, %u new. RETURN: read; ESC: feeds" : "%u posts. RETURN: read; ESC: the feeds",
            nitems, fresh);
    ui_status(&win, row);
}
