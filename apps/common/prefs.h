/*
 * FujiNet for GEOS: the settings Headlines, Weather and Scores share, in the data file "FujiNet Prefs" (key=value lines)
 */

#ifndef PREFS_H
#define PREFS_H

#ifndef FN_SERVER
#define FN_SERVER "N:HTTP://localhost:8089"
#endif

typedef struct {
    char region[3];     /* us, ca, uk, eu */
    char temp[2];       /* c, f */
    char wind[4];       /* kmh, mph, ms */
    char precip[3];     /* mm, in */
    char datefmt[5];    /* mdy, dmy, dmy., ymd */
    char clock[3];      /* 12, 24 */
    char lang[3];       /* en, de, fr, es, it, pl, cs */
    char server[48];    /* N:HTTPS://host[:port] of the apps' server */
    char place[41];     /* the Weather app's place */
    char lat[10], lon[10];
    char headlines[16]; /* the Headlines app's source */
    char scores[16];    /* the Scores app's league */
    char store[2];      /* the GEOS Store's drive to install on: a, b (empty: the one it runs from) */
    char pictures[4];   /* on, off: Headlines (and readers) load a story's picture as it opens */
} prefs_t;

extern prefs_t prefs;

/* read the file (or the defaults: US, the build's server), returns 1 if there was a file */
unsigned char prefs_load(void);
/* write it, returns 0 on success (a GEOS error otherwise, and a message has said so) */
unsigned char prefs_save(void);
/* a region's preset for all units and formats */
void prefs_region(const char *region);
/* "region=..&temp=..&wind=..&precip=..&datefmt=..&clock=..&lang=..[&charset=geos1]" for the server */
const char *prefs_query(void);
/* 1: the language's font is loaded (font.c), ask for its letters with accents (charset=geos1) */
extern unsigned char prefs_charset;
/* URL-encode s (for a query value) into out, at most size bytes */
void url_encode(char *out, const char *s, unsigned size);

#endif
