/*
 * FujiNet Books, record 9 (books.h): the options menu's choices (the reading font, a tint, dark mode), kept in the
 * "Books Prefs" file. No screen of its own: record 0 runs it over the screen's record (as it does help) and loads
 * that again after, or opens the screen again when the font changed and it shows pages (the place being read is
 * kept by its text: it opens at the same words, on the page that's theirs now, books.py's layout).
 *
 * The fonts: GEOS's own, with the language's letters past ASCII (FujiNet Fonts' record for FujiNet Prefs'
 * language: tools/mkfont.py), or ASCII alone without that file; New Century Schoolbook (record 3); a sans serif
 * (X11's Lucida Sans 10, record 10). The chosen one is read to FONT_AT; any that can't be read: GEOS's, plain.
 *
 * The colours: a tint, light (dark text on a light background) or dark (light text on a dark one). Each is the
 * background's hue and brightness (COLPF2) and the text's brightness (COLPF1: in hi-res the text has the
 * background's hue, so only its brightness is chosen). GEOS's blue first.
 *
 * The options menu has two submenus, fonts and colours (books.c); they mark the choices in reverse: each item's
 * text has a CREV_ON before it, its text pointer is on it (marked) or just past it.
 */

#include <geos.h>
#include <string.h>
#include "ui.h"
#include "datafile.h"
#include "books.h"

#define ITEM_TINT OPTION_TINT     /* the choices: the fonts 0-2 (fontMenu), the tints 3-7 and dark mode 8 (colourMenu) */
#define ITEM_DARK 8

static const unsigned char colours[5][4] = {
    /* light: bg, text   dark: bg, text */
    { 0x9a, 0x94,        0x94, 0x0a },  /* GEOS blue (light: GEOS's own; dark: as Atari BASIC's screen) */
    { 0x0c, 0x02,        0x02, 0x0c },  /* grey: paper, or night */
    { 0x2c, 0x24,        0x24, 0x0c },  /* sepia: warm and soft */
    { 0x1c, 0x02,        0x10, 0x0c },  /* amber: dark, an amber monitor's */
    { 0x7c, 0x02,        0x72, 0x0c },  /* dark blue: deep (dark) or a pale blue (light) */
};

static void colours_set(void)
{
    const unsigned char *c = colours[opts.tint] + (opts.dark << 1);
    screen_colors(c[0], c[1]);
}

/* the reading font read to FONT_AT, its layout for the page and the server (textLines, textStep, textBase, fontArg) */
static void font_load(void)
{
    const char *file = progname;
    unsigned char rec = opts.font == FONT_SANS ? REC_SANS : SCR_FONT, ok = 0;

    if (opts.font == FONT_SYSTEM) {
        file = "FujiNet Fonts";
        rec = langNo;
    }
    if (rec != 0xff && !OpenRecordFile((char *)file)) {
        if (!PointRecord(rec) && !ReadRecord(FONT_AT, FONT_MAX))
            ok = 1;
        CloseRecordFile();
    }
    fontPlain = !ok;
    if (ok && opts.font != FONT_SYSTEM) {
        textLines = 13, textStep = 13, textBase = 8;        /* (11 rows tall, the baseline 8 down) */
        strcpy(fontArg, opts.font == FONT_SANS ? "sans" : "book");
        return;
    }
    textLines = 15, textStep = 11, textBase = 6;            /* GEOS's font: 9 rows, the baseline 6 down */
    strcpy(fontArg, "system");
    if (ok) {
        strcat(fontArg, "&lang=");
        strcat(fontArg, lang);
    }
}

static unsigned char chosen(unsigned char n)
{
    if (n < ITEM_TINT)
        return opts.font == n;
    if (n < ITEM_DARK)
        return opts.tint == n - ITEM_TINT;
    return opts.dark;
}

static void option_mark(void)
{
    unsigned char n;
    struct menuitem *m;
    char *t;

    for (n = 0; n < ITEM_DARK + 1; ++n) {
        m = n < ITEM_TINT ? &fontMenu.items[n] : &colourMenu.items[n - ITEM_TINT];
        t = m->name;
        if (*t == REV_ON)
            ++t;
        m->name = chosen(n) ? t - 1 : t;
    }
}

static void save(void)
{
    if (save_data("Books Prefs", "Books Prefs V1.1", 0, &opts, sizeof(opts), HDR))
        ui_message("Can't save the options.", "");
}

void options_start(void)
{
    if (FindFile("Books Prefs") || ReadFile(&dirEntryBuf.n_block, (char *)&opts, sizeof(opts))
        || opts.version != OPTIONS_VERSION || opts.font > FONT_SANS || opts.tint > 4 || opts.dark > 1) {
        opts.version = OPTIONS_VERSION;
        opts.font = FONT_SYSTEM;
        opts.tint = opts.dark = 0;
    }
    colours_set();
    font_load();
    option_mark();
}

unsigned char option_pick(unsigned char n)
{
    unsigned char font = 0;

    if (n < ITEM_TINT) {
        if (opts.font == n)
            return 0;
        opts.font = n;
        font_load();
        font = 1;
    } else if (n < ITEM_DARK) {
        opts.tint = n - ITEM_TINT;
    } else {
        opts.dark ^= 1;
    }
    colours_set();
    option_mark();
    save();
    return font;
}
