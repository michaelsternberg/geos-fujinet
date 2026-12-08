/*
 * FujiNet for GEOS: shared settings in "FujiNet Prefs" (see prefs.h), as key=value lines, so that the file is
 * readable (and the server's presets match: server/geosnet/regional.py)
 */

#include <geos.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "prefs.h"
#include "datafile.h"
#include "prefs_icon.h"            /* (build/icons: icons/prefs.txt) */

prefs_t prefs;

static const char fname[] = "FujiNet Prefs";
static char buf[400];
static struct fileheader hdr;

typedef struct {
    const char *key;
    char *val;
    unsigned char size;
} entry;

static const entry entries[] = {
    { "region", prefs.region, sizeof(prefs.region) },
    { "temp", prefs.temp, sizeof(prefs.temp) },
    { "wind", prefs.wind, sizeof(prefs.wind) },
    { "precip", prefs.precip, sizeof(prefs.precip) },
    { "datefmt", prefs.datefmt, sizeof(prefs.datefmt) },
    { "clock", prefs.clock, sizeof(prefs.clock) },
    { "lang", prefs.lang, sizeof(prefs.lang) },
    { "server", prefs.server, sizeof(prefs.server) },
    { "place", prefs.place, sizeof(prefs.place) },
    { "lat", prefs.lat, sizeof(prefs.lat) },
    { "lon", prefs.lon, sizeof(prefs.lon) },
    { "headlines", prefs.headlines, sizeof(prefs.headlines) },
    { "scores", prefs.scores, sizeof(prefs.scores) },
    { "store", prefs.store, sizeof(prefs.store) },
    { "pictures", prefs.pictures, sizeof(prefs.pictures) },
};
#define NENTRIES (sizeof(entries) / sizeof(entries[0]))

static void set(char *dst, const char *src, unsigned char size)
{
    strncpy(dst, src, size - 1);
    dst[size - 1] = 0;
}

void prefs_region(const char *region)
{
    /* as server/geosnet/regional.py PRESETS */
    if (!strcmp(region, "ca")) {
        strcpy(prefs.temp, "c"); strcpy(prefs.wind, "kmh"); strcpy(prefs.precip, "mm");
        strcpy(prefs.datefmt, "ymd"); strcpy(prefs.clock, "12");
    } else if (!strcmp(region, "uk")) {
        strcpy(prefs.temp, "c"); strcpy(prefs.wind, "mph"); strcpy(prefs.precip, "mm");
        strcpy(prefs.datefmt, "dmy"); strcpy(prefs.clock, "24");
    } else if (!strcmp(region, "eu")) {
        strcpy(prefs.temp, "c"); strcpy(prefs.wind, "kmh"); strcpy(prefs.precip, "mm");
        strcpy(prefs.datefmt, "dmy."); strcpy(prefs.clock, "24");
    } else {
        region = "us";
        strcpy(prefs.temp, "f"); strcpy(prefs.wind, "mph"); strcpy(prefs.precip, "in");
        strcpy(prefs.datefmt, "mdy"); strcpy(prefs.clock, "12");
    }
    set(prefs.region, region, sizeof(prefs.region));
    prefs.headlines[0] = 0;      /* the region's first source */
}

static void defaults(void)
{
    memset(&prefs, 0, sizeof(prefs));
    prefs_region("us");
    strcpy(prefs.lang, "en");
    strcpy(prefs.server, FN_SERVER);
    strcpy(prefs.pictures, "on");
}

unsigned char prefs_load(void)
{
    char *p, *eq, *nl;
    unsigned char i;
    unsigned len;

    defaults();
    if (FindFile(fname))
        return 0;
    if (ReadFile(&dirEntryBuf.n_block, buf, sizeof(buf) - 1) && r7 == (unsigned)buf)
        return 0;
    len = r7 - (unsigned)buf;
    buf[len] = 0;
    for (p = buf; *p; p = nl + 1) {
        nl = strchr(p, '\r');
        if (!nl)
            nl = p + strlen(p) - 1;
        *nl = 0;
        eq = strchr(p, '=');
        if (eq) {
            *eq = 0;
            for (i = 0; i < NENTRIES; ++i)
                if (!strcmp(p, entries[i].key))
                    set(entries[i].val, eq + 1, entries[i].size);
        }
        if (!nl[1])
            break;
    }
    if (!prefs.server[0])
        strcpy(prefs.server, FN_SERVER);
    return 1;
}

unsigned char prefs_save(void)
{
    unsigned char i;
    unsigned len = 0;

    for (i = 0; i < NENTRIES; ++i)
        len += sprintf(buf + len, "%s=%s\r", entries[i].key, entries[i].val);
    i = save_data(fname, "FujiNet Prefs V1.0", prefs_icon, buf, len, &hdr);
    if (i) {                            /* (a disk mounted read-only in FujiNet, a full disk...) */
        strcpy(buf, "Couldn't save FujiNet Prefs: disk error ");
        utoa(i, buf + strlen(buf), 10);
        DlgBoxOk(buf, "(Mounted read-only in FujiNet?)");
    }
    return i;
}

static char query[96];
unsigned char prefs_charset;

const char *prefs_query(void)
{
    /* charset geos1: letters with accents as the language's font has them (font.c, server/geosnet/charset.py) */
    sprintf(query, "region=%s&temp=%s&wind=%s&precip=%s&datefmt=%s&clock=%s&lang=%s%s", prefs.region,
            prefs.temp, prefs.wind, prefs.precip, prefs.datefmt, prefs.clock, prefs.lang,
            prefs_charset ? "&charset=geos1" : "");
    return query;
}

void url_encode(char *out, const char *s, unsigned size)
{
    static const char hex[] = "0123456789ABCDEF";
    unsigned n = 0;
    unsigned char c;

    for (; *s && n + 4 < size; ++s) {
        c = *s;
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '.' ||
            c == '_') {
            out[n++] = c;
        } else {
            out[n++] = '%';
            out[n++] = hex[c >> 4];
            out[n++] = hex[c & 15];
        }
    }
    out[n] = 0;
}
