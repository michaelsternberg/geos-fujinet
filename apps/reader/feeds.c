/*
 * FujiNet Reader, record 1 (reader.h): the feeds and their new posts
 *
 * The feeds are the disk's "Reader Feeds" (a GEOS data file, its own class), a line each:
 *     <id>|<newest post read>|<language>|<name>|<address>|<place>\r
 * the place: the post last read, "<key>.<page>.<scroll>" (none in 0.3's lines), saved as the feeds are seen again
 * made from the server's defaults (/v1/reader/defaults) the first time. Their new posts are asked for once a
 * session (and with R): /v1/reader/counts, a few feeds a request. Opening a feed marks its posts read: the newest
 * post's key the server gave with the counts is written to the file.
 *
 * The feeds menu (record 0's, through feedAction): a feed added by a site's or a feed's address (/v1/reader/find:
 * FEED|<id>|<name>|<address>|<language>, a line each feed found there, a yes or no asked for each), the selected
 * one renamed or removed. OPTION+up and OPTION+down move the highlighted feed (saved each time).
 */

#include <geos.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "fujinet.h"
#include "ui.h"
#include "font.h"
#include "prefs.h"
#include "datafile.h"
#include "reader.h"
#include "reader_icon.h"        /* (build/icons: icons/reader.txt, as an array) */

#define MAXFEEDS 24
#define FILE_MAX 2900           /* the file at most: it's written from a copy after it in BUF */
#define PER_ASK 9               /* feeds a counts request (FujiNet's 256 characters) */

static const char fname[] = "Reader Feeds";
/* the feeds' fields, a list each, in the file's order (one table: filled, and a feed moved, in a loop) */
static char *fl[6][MAXFEEDS];
#define fid fl[0]
#define fkey fl[1]
#define flang fl[2]
#define fname_ fl[3]
#define furl fl[4]
#define fplace fl[5]
static unsigned char nfeeds;
static unsigned fileLen;
/* the counts, kept from one visit to the next: in record 0's memory (BSS), not this record's (OVBSS1) */
#pragma bss-name (push, "BSS")
static unsigned char counted, cnt[MAXFEEDS], cflag[MAXFEEDS];
static unsigned char chosen;    /* the feed highlighted here + 1, for the feeds menu (0: none, the one read's) */
static char newest[MAXFEEDS][7];
#pragma bss-name (pop)
/* the file's header block while it's written: the end of BUF (FIND_AT, refind's, not in use then) */
#define hdr (*(struct fileheader *)FIND_AT)

/* the feeds menu's: a feed's name (asked for), and one to leave out (0xff: none) */
static char t[41], place[20];
static unsigned char removed = 0xff;

static unsigned char save(void)
{
    char *out = BUF + fileLen + 1, *p = out, **q;
    unsigned char i, j;
    for (i = 0; i < nfeeds; ++i)
        if (i != removed) {
            for (q = &fl[0][i], j = 6; j; --j, q += MAXFEEDS) {
                p += strlen(strcpy(p, *q));
                *p++ = '|';
            }
            p[-1] = '\r';
        }
    i = save_data(fname, "Reader Feeds V1.0", reader_icon, out, p - out, &hdr);
    if (i)
        ui_message("Couldn't save the feeds.", "(Mounted read-only in FujiNet?)");
    return i;
}

/* FEED|<id>|<name>|<address>|<language> (find's, the defaults'; f[0] made ""): the file's order */
static const unsigned char feed[6] = { 1, 0, 4, 2, 3, 0 };

/* a feed's fields (v[ord[0]] its id... in the file's order) put after the others */
static void put(char **v, const unsigned char *ord)
{
    char **q = &fl[0][nfeeds++];
    unsigned char j;
    for (j = 0; j < 6; ++j, q += MAXFEEDS)
        *q = v[ord[j]];
}

/* the file into BUF, its lines into the arrays; 0 if there's none */
static unsigned char readFile(void)
{
    static char *f[6];
    char *p, *nl;
    nfeeds = 0;
    if (FindFile(fname))
        return 0;
    if (ReadFile(&dirEntryBuf.n_block, BUF, FILE_MAX) && r7 == (unsigned)BUF)
        return 0;
    fileLen = r7 - (unsigned)BUF;
    BUF[fileLen] = 0;
    for (p = BUF; *p && nfeeds < MAXFEEDS; p = nl) {
        nl = strchr(p, '\r');
        if (nl)
            *nl++ = 0;
        else
            nl = p + strlen(p);
        f[5] = "";
        if (split(p, f, 6) >= 5 && strlen(f[0]) == 8) {
            static const unsigned char line[6] = { 0, 1, 2, 3, 4, 5 };
            put(f, line);
        }
    }
    return 1;
}

/* the first time: the server's defaults, written as the file */
static unsigned char defaults(void)
{
    static char *f[5];
    char *p, *nl;
    int got;
    ui_status(&win, "Getting the feeds to start with...");
    sprintf(url, "%s/v1/reader/defaults", prefs.server);
    got = http_get(url, BUF, BUF_SIZE / 2);
    if (got < 0) {
        ui_status(&win, "");
        ui_net_error("Can't get the feeds.", prefs.server);
        return 0;
    }
    fileLen = got;
    nfeeds = 0;
    for (p = BUF; p && *p && nfeeds < MAXFEEDS; p = nl) {
        nl = strchr(p, '\n');
        if (nl)
            *nl++ = 0;
        if (!strncmp(p, "FEED|", 5) && split(p, f, 5) == 5) {
            f[0] = "";
            put(f, feed);
        }
    }
    return nfeeds && !save() && readFile();
}

/* the name the user wants: t's, as it's asked for; 0 if none */
static unsigned char named(void)
{
    char *p;
    if (!ui_ask("The feed's name:", t, 40) || !t[0])
        return 0;
    for (p = t; *p; ++p)
        if (*p == '|')
            *p = '/';
    return 1;
}

static unsigned char find(const char *id);

/* a site's or feed's address asked for, its feeds found, the one the user wants named and added (at the end) */
static void add(void)
{
    static char addr[61], *f[5];
    char *p, *nl;
    unsigned char n;
    addr[0] = 0;
    if (nfeeds >= MAXFEEDS || fileLen > FILE_MAX - 300) {
        ui_message("There's no room for more feeds.", "(Remove one first.)");
        return;
    }
    if (!ui_ask("A site's or feed's address:", addr, 60) || !addr[0])
        return;
    ui_status(&win, "Looking for its feeds...");
    url_encode(FIND_AT, addr, 200);
    sprintf(url, "%s/v1/reader/find?url=%s", prefs.server, FIND_AT);
    if (http_get(url, FIND_AT, 319) < 0) {
        ui_net_error("Can't look for its feeds.", prefs.server);
        return;
    }
    for (p = FIND_AT; *p; p = nl) {
        nl = strchr(p, '\n');
        if (nl)
            *nl++ = 0;
        else
            nl = p + strlen(p);
        n = split(p, f, 5);
        if (n == 2 && !strcmp(f[0], "ERR")) {
            ui_message(f[1], addr);
            return;
        }
        if (n < 5 || strcmp(f[0], "FEED"))
            continue;
        n = find(f[1]);
        if (n != 0xff) {
            ui_message("That feed is in your feeds already:", fname_[n]);
            return;
        }
        if (nl[0] && DlgBoxYesNo("Add this feed?", f[2]) != YES)
            continue;           /* (the last one found added without asking) */
        strncpy(t, f[2], 40);
        if (!f[4][0])
            f[4] = "en";
        if (named()) {
            strcpy(feedId, f[1]);   /* (before save(): its file header is written where find's answer is) */
            f[0] = "";
            f[2] = t;
            put(f, feed);           /* (at the end: nfeeds < MAXFEEDS, above) */
            save();
            counted = 0;
        }
        return;
    }
}

static unsigned char find(const char *id)
{
    unsigned char i;
    for (i = 0; i < nfeeds; ++i)
        if (!strcmp(fid[i], id))
            return i;
    return 0xff;
}

/* feeds from..to-1's counts asked; the ones the server didn't know marked (cflag 'u') */
static unsigned char ask(unsigned char from, unsigned char to, unsigned char only_unknown)
{
    static char *f[5];
    char *p, *nl, *ans = BUF + fileLen + 1;
    unsigned char i, n = 0;
    int got;
    p = url + sprintf(url, "%s/v1/reader/counts?f=", prefs.server);
    for (i = from; i < to; ++i) {
        if (only_unknown && cflag[i] != 'u')
            continue;
        p += sprintf(p, "%s%s.%s", n++ ? "," : "", fid[i], fkey[i]);
    }
    if (!n)
        return 1;
    got = http_get(url, ans, BUF_SIZE - fileLen - 330);
    if (got < 0)
        return 0;
    for (p = ans; p && *p; p = nl) {
        nl = strchr(p, '\n');
        if (nl)
            *nl++ = 0;
        n = split(p, f, 5);
        i = find(f[1]);
        if (i == 0xff)
            continue;
        if (!strcmp(f[0], "COUNT") && n == 5) {
            cnt[i] = (unsigned char)atoi(f[2]);
            cflag[i] = f[3][0];
            strncpy(newest[i], f[4], 6);
        } else if (!strcmp(f[0], "UNKNOWN"))
            cflag[i] = 'u';
    }
    return 1;
}

static void count(void)
{
    unsigned char i, again = 0;
    ui_status(&win, "Looking for new posts...");
    for (i = 0; i < nfeeds; i += PER_ASK)
        if (!ask(i, i + PER_ASK < nfeeds ? i + PER_ASK : nfeeds, 0)) {
            ui_net_error("Can't look for new posts.", prefs.server);
            return;
        }
    /* a server that didn't know some (restarted, or another of its machines): told them again, asked again */
    for (i = 0; i < nfeeds; ++i)
        if (cflag[i] == 'u') {
            if (refind(fid[i], furl[i]))
                again = 1;
            else
                cflag[i] = '!';
        }
    if (again)
        ask(0, nfeeds, 1);
    counted = 1;
}

static const char *item(unsigned char n)
{
    return fname_[n];
}

static void row_draw(unsigned char n, unsigned char y, unsigned left, unsigned right)
{
    static char c[12];
    static unsigned char f, k;
    unsigned w;
    c[0] = 0;
    f = cflag[n];
    k = cnt[n];
    if (f == '!' || f == 'u')
        strcpy(c, "?");
    else if (k)
        sprintf(c, "%u%s new", k, f == '+' ? "+" : "");
    w = ui_width(c);
    ui_text_fit(fname_[n], y, left, right - left - w - 12);
    if (c[0]) {
        PutString(CBOLDON, 0, 0);
        ui_text(c, y, right - w - 4);
        PutString(CPLAINTEXT, 0, 0);
    }
}

static void picked(unsigned char n)
{
    chosen = n + 1;
}

static void opened(unsigned char n)
{
    /* (statics, an array's element fetched once: cc65's code for them is much smaller) */
    static char *nw;
    static unsigned char other, fresh;
    if (n == 0xff)
        return;
    chosen = 0;
    /* its posts fetched again (stories.c): this screen's file took their memory (BUF), the same feed's too */
    nitems = 0;
    nw = newest[n];
    other = strcmp(feedId, fid[n]) != 0;
    fresh = nw[0] && strcmp(nw, fkey[n]);
    if (other || fresh)
        strcpy(seenKey, fkey[n]);       /* the posts after it new (another feed, or new posts) */
    if (other) {                        /* another feed: its place as saved */
        storyN = 0;
        strncpy(postKey, fplace[n], sizeof(postKey) - 1);
        page = 0;                       /* (the place read by stories.c) */
    }
    strcpy(feedId, fid[n]);
    strncpy(feedLang, flang[n], 2);
    strncpy(feedName, fname_[n], sizeof(feedName) - 1);
    strncpy(feedUrl, furl[n], sizeof(feedUrl) - 1);
    /* its posts read from now: the newest one kept */
    if (fresh) {
        fkey[n] = nw;
        save();
    }
    cnt[n] = 0;
    cflag[n] = 0;
    want = SCR_STORIES;
}

/* the highlighted feed one up or down (KEY_UP, KEY_DOWN), its fields and count with it, and saved; the list's own
   key moves the highlight after it. (Statics: cc65's code for them is much smaller.) */
static unsigned char ma, mb;
static char **sq, t7[7];

/* elements ma and mb of the array at p (n bytes each) swapped */
static void swap(char *p, unsigned char n)
{
    char *x = p + ma * n, *y = p + mb * n;
    memcpy(t7, x, n);
    memcpy(x, y, n);
    memcpy(y, t7, n);
}

static void move(unsigned char k)
{
    ma = list.sel;
    mb = k == KEY_UP ? ma - 1 : ma + 1;
    if (ma == 0xff || mb >= nfeeds)
        return;
    for (sq = fl[0]; sq < fl[6]; sq += MAXFEEDS)
        swap((char *)sq, 2);
    swap(cnt, 1);
    swap(cflag, 1);
    swap(newest[0], 7);
    ui_list_key(&list, k);
    ui_list_draw(&list);
    save();
}

static unsigned char key(char k)
{
    if (k == 'r' || k == 'R') {
        counted = 0;
        feeds_open();
        return 1;
    }
    if (k == (char)('-' | 0x80) || k == (char)('=' | 0x80))     /* (the arrows without CTRL) */
        k = k == (char)('-' | 0x80) ? (char)(KEY_UP | 0x80) : (char)(KEY_DOWN | 0x80);
    if (k == (char)(KEY_UP | 0x80) || k == (char)(KEY_DOWN | 0x80)) {     /* OPTION+up, OPTION+down */
        move(k & 0x7f);
        return 1;
    }
    return ui_list_key(&list, k);
}

static unsigned char click(void)
{
    return ui_list_click(&list);
}

void feeds_open(void)
{
    unsigned char i, cur;
    screenKey = key;
    screenClick = click;
    ui_list_init(&list, &listArea);
    font_lang(prefs.lang);
    ui_window(&win, "Feeds");
    if (!readFile() && !defaults()) {
        nfeeds = 0;
    }
    /* the place in the feed just read, saved with it when it moved */
    i = cur = find(feedId);
    if (i != 0xff && postKey[0] && page) {
        sprintf(place, "%s.%u.%u", postKey, page, postOff);
        if (strcmp(place, fplace[i])) {
            fplace[i] = place;      /* (save()'s: the file's lines again) */
            save();
        }
    }
    if (!counted && nfeeds)
        count();
    list.item = item;
    list.draw = row_draw;
    list.picked = picked;
    list.opened = opened;
    list.count = nfeeds;
    list.top = 0;
    list.sel = cur == 0xff && nfeeds ? 0 : cur;     /* the feed read, or the first */
    if (chosen && chosen <= nfeeds)     /* (the one highlighted, for the feeds menu) */
        list.sel = chosen - 1;
    if (list.sel != 0xff && list.sel >= list.rows)
        list.top = list.sel - list.rows + 1;
    ui_window(&win, "Feeds");
    ui_list_draw(&list);
    sprintf(row, "%u feeds. RETURN: read; R: look for new posts", nfeeds);
    ui_status(&win, row);
    /* the feeds menu's choice; the screen again after it (the counts asked again after an add or a remove: they go
       by the file's order) */
    i = list.sel;
    if (feedAction == FA_ADD)
        add();
    else if (i == 0xff || !feedAction)
        ;
    else if (feedAction == FA_RENAME) {
        strcpy(t, fname_[i]);
        if (named()) {
            fname_[i] = t;
            save();
        }
    } else if (DlgBoxYesNo("Remove this feed?", fname_[i]) == YES) {
        removed = i;
        save();
        counted = 0;
    }
    if (feedAction) {
        if (feedAction != FA_RENAME)    /* (added or removed: the list's order changed) */
            chosen = 0;
        feedAction = 0;
        removed = 0xff;
        want = SCR_FEEDS;
    }
}
