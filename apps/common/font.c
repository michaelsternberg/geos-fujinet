/*
 * FujiNet for GEOS: a language's font from "FujiNet Fonts" (font.h)
 */

#include <geos.h>
#include <string.h>

#include "font.h"
#include "prefs.h"
#include "ui.h"

static const char fontFile[] = "FujiNet Fonts";
static const char langs[] = "endefresitplcs";      /* the records' order: the server's regional.LANGS */

unsigned char font_lang(const char *lang)
{
    unsigned char n, ok = 0;

    for (n = 0; langs[2 * n]; ++n)
        if (langs[2 * n] == lang[0] && langs[2 * n + 1] == lang[1])
            break;
    if (langs[2 * n] && !OpenRecordFile((char *)fontFile)) {
        if (!PointRecord(n) && !ReadRecord(FONT_RAM, FONT_RAM_SIZE))
            ok = 1;
        CloseRecordFile();
    }
    ui_font(ok ? (struct fontdesc *)FONT_RAM : NULL);
    prefs_charset = ok;
    return ok;
}
