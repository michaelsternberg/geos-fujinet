/*
 * FujiNet Reader, record 2 (reader.h): a feed's stories, newest first, from the server
 *
 *   GET <server>/v1/headlines?src=<id>&region=..&n=20&pics=1&max=..   FEED|id|name|updated,
 *                                                                     ITEM|headline|when|summary|picture...
 */

#include <geos.h>
#include <string.h>
#include <stdio.h>
#include "fujinet.h"
#include "ui.h"
#include "prefs.h"
#include "reader.h"

static unsigned char whenW;

static const char *item(unsigned char n)
{
    return title[n];
}

static void row_draw(unsigned char n, unsigned char y, unsigned left, unsigned right)
{
    ui_text_fit(when[n], y, left, whenW);
    ui_text_fit(title[n], y, left + whenW, right - left - whenW);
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
    want = SCR_STORY;
}

static void fetch(void)
{
    static char *f[5];
    char *p, *nl;
    unsigned char n;
    int got;

    nitems = 0;
    dropped = 0;
    used = 0;
    ui_window(&win, feedName);
    ui_status(&win, "Getting the stories...");
    sprintf(url, "%s/v1/headlines?n=%u&pics=1&max=%u&src=%s&region=%s&lang=%s", prefs.server, MAXITEMS,
            BUF_SIZE - 1, feedId, feedRegion, prefs.lang);
    got = http_get(url, BUF, BUF_SIZE);
    if (got < 0) {
        ui_status(&win, "");
        ui_net_error("Can't get the stories.", prefs.server);
        return;
    }
    used = got + 1;
    for (p = BUF; p && *p; p = nl) {
        nl = strchr(p, '\n');
        if (nl)
            *nl++ = 0;
        if (!strncmp(p, "ITEM|", 5) && nitems < MAXITEMS) {
            n = split(p, f, 5);
            if (n >= 4) {
                title[nitems] = f[1];
                when[nitems] = f[2];
                summary[nitems] = f[3];
                picId[nitems++] = n == 5 ? f[4] : "";
            }
        } else if (!strncmp(p, "ERR|", 4))
            ui_message("The server says:", p + 4);
    }
}

void stories_open(void)
{
    static char t[48];
    unsigned char i;
    unsigned w;

    /* fetched again when another feed was chosen, or a picture took their memory */
    if (!nitems || dropped)
        fetch();
    list.item = item;
    list.draw = row_draw;
    list.picked = picked;
    list.opened = opened;
    list.count = nitems;
    list.sel = storyN < nitems ? storyN : 0xff;
    if (list.sel != 0xff && (list.sel < list.top || list.sel >= list.top + list.rows))
        list.top = list.sel;
    whenW = 0;
    for (i = 0; i < nitems; ++i) {
        w = ui_width(when[i]);
        if (w > whenW)
            whenW = (unsigned char)w;
    }
    if (whenW)
        whenW += 8;
    ui_window(&win, feedName);
    ui_list_draw(&list);
    sprintf(t, "%u stories; ESC: the feeds", nitems);
    ui_status(&win, t);
}
