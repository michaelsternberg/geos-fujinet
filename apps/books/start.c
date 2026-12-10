/*
 * FujiNet Books, record 4 (books.h): what's done once, as the program starts. The shared settings ("FujiNet
 * Prefs", common/prefs.c, built into this record rather than record 0): the apps' server and the language are kept
 * from them, so record 0 has room for what all the screens share (the lists: common/uilist.c). Then Books' own
 * options ("Books Prefs": the colours, the reading font, which is read in)
 */

#include <geos.h>
#include <string.h>
#include "prefs.h"
#include "books.h"
#include "fontload.h"

static const char langs[] = "endefresitplcs";      /* FujiNet Fonts' records' order: the server's regional.LANGS */

void books_start(void)
{
    unsigned char n;

    prefs_load();
    strcpy(server, prefs.server);
    strncpy(lang, prefs.lang, 2);
    langNo = 0xff;
    for (n = 0; langs[2 * n]; ++n)
        if (langs[2 * n] == lang[0] && langs[2 * n + 1] == lang[1])
            langNo = n;
    if (!FindFile("Books Prefs"))
        ReadFile(&dirEntryBuf.n_block, (char *)&opts, sizeof(opts));
    if (opts.font > FONT_SYSTEM || opts.tint > 4 || opts.dark > 1)
        opts.font = opts.tint = opts.dark = 0;
    colours_set();
    font_load();
}
