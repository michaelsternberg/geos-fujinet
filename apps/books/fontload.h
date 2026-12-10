/*
 * FujiNet Books: the reading font (opts.font) read to FONT_AT, and its layout for the page and the server
 * (books.h's textLines, textStep, textBase, fontArg). Included by the records that choose it, the start's and the
 * options': a record can't call another's code, and two can't both export it.
 *
 * Schoolbook and sans serif are this program's records 3 and 10; the system font is FujiNet Fonts' record for the
 * language (tools/mkfont.py: GEOS's own font with the language's letters past ASCII), or, without that file on
 * the disk, GEOS's own (ASCII: fontPlain). Any font that can't be read: the system font, plain.
 */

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
