/*
 * FujiNet Reader, record 5 (reader.h): the help menu's keys, a dialog over the screen
 *
 * Record 0 loads this record over the screen's, shows the dialog, then loads the screen's record again: the screen
 * isn't opened again, its variables are where they were (OVBSSn and record 0's), so this record has none.
 */

#include <geos.h>
#include "reader.h"

#define KX 12               /* the keys' column, and their meaning's */
#define MX 96
#define LN(n) (14 + 11 * (n))

static const dlgBoxStr keys = {
    DB_SETPOS(1, 8, 183, 16, 303),       /* (its shadow 8 lines below: on the screen, 200 lines) */
    DB_TXTSTR(KX, LN(0), CBOLDON "Reading a post"),
    DB_TXTSTR(KX, LN(1), CPLAINTEXT "SPACE, ->"),
    DB_TXTSTR(MX, LN(1), "the next screen, on to the next page"),
    DB_TXTSTR(KX, LN(2), "<-"),
    DB_TXTSTR(MX, LN(2), "a screen back, to the page before"),
    DB_TXTSTR(KX, LN(3), "up, down"),
    DB_TXTSTR(MX, LN(3), "a few lines"),
    DB_TXTSTR(KX, LN(4), "N, P"),
    DB_TXTSTR(MX, LN(4), "the next, the previous page"),
    DB_TXTSTR(KX, LN(5), "T, B"),
    DB_TXTSTR(MX, LN(5), "the post's top, its bottom"),
    DB_TXTSTR(KX, LN(6), "RETURN, ESC"),
    DB_TXTSTR(MX, LN(6), "back to the posts"),
    DB_TXTSTR(KX, LN(7), "The arrows need no CTRL, here or in lists: - = + *"),
    DB_TXTSTR(KX, LN(8) + 4, CBOLDON "Lists"),
    DB_TXTSTR(KX, LN(9) + 4, CPLAINTEXT "up, down (- =)"),
    DB_TXTSTR(MX, LN(9) + 4, "choose"),
    DB_TXTSTR(KX, LN(10) + 4, "RETURN"),
    DB_TXTSTR(MX, LN(10) + 4, "open"),
    DB_TXTSTR(KX, LN(11) + 4, "ESC"),
    DB_TXTSTR(MX, LN(11) + 4, "back to the feeds (the posts' list)"),
    DB_TXTSTR(KX, LN(12) + 4, "R"),
    DB_TXTSTR(MX, LN(12) + 4, "the feeds' new posts counted again"),
    DB_TXTSTR(KX, LN(13) + 4, "OPTION up, down"),
    DB_TXTSTR(MX, LN(13) + 4, "move the feed"),  /* (left of OK) */
    DB_ICON(OK, 28, 158),
    DB_END
};

void help_run(void)
{
    DoDlgBox(&keys);
}
