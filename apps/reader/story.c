/*
 * FujiNet Reader, record 3 (reader.h): a story's page (common/article.c, built into this record), its picture in
 * the memory after the stories, or in theirs (room(): they're fetched again on the way back)
 */

#include <geos.h>
#include <string.h>
#include <stdio.h>
#include "ui.h"
#include "prefs.h"
#include "article.h"
#include "reader.h"

/* the page's texts, kept when a picture takes the stories' memory */
static char keepWhen[24], keepText[262];

static char *room(unsigned need, unsigned *max)
{
    (void)need;
    if (!dropped) {
        strncpy(keepWhen, ui_page.when, sizeof(keepWhen) - 1);
        strncpy(keepText, ui_page.text, sizeof(keepText) - 1);
        ui_page.when = keepWhen;
        ui_page.text = keepText;
        dropped = 1;
    }
    *max = BUF_SIZE;
    return BUF;
}

void story_open(void)
{
    unsigned char n = storyN;
    ui_window(&win, feedName);
    ui_status(&win, "Cursor keys scroll; click or RETURN: the stories");
    sprintf(row, CBOLDON "%.97s", title[n]);
    ui_page.title = row;
    ui_page.when = when[n];
    ui_page.text = summary[n];
    ui_page.picId = picId[n];
    ui_page.buf = BUF + used;
    ui_page.max = BUF_SIZE - used;
    ui_page.room = room;
    ui_article_open(strcmp(prefs.pictures, "off") != 0);
}
