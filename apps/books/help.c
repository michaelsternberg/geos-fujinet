/*
 * FujiNet Books, record 5 (books.h): the help menu's keys, a dialog over the screen
 *
 * Record 0 loads this record over the screen's, shows the dialog, then loads the screen's record again: the screen
 * isn't opened again, its variables are where they were (OVBSSn and record 0's), so this record has none.
 */

#include <geos.h>
#include "books.h"

#define KX 12               /* the keys' column, and their meaning's */
#define MX 96
#define LN(n) (14 + 11 * (n))

static const dlgBoxStr keys = {
    DB_SETPOS(1, 8, 183, 16, 303),       /* (its shadow 8 lines below: on the screen, 200 lines) */
    DB_TXTSTR(KX, LN(0), CBOLDON "Reading a book"),
    DB_TXTSTR(KX, LN(1), CPLAINTEXT "SPACE, -> (*), N"),
    DB_TXTSTR(MX, LN(1), "the next page"),
    DB_TXTSTR(KX, LN(2), "<- (+), P"),
    DB_TXTSTR(MX, LN(2), "the page before"),
    DB_TXTSTR(KX, LN(3), "ESC"),
    DB_TXTSTR(MX, LN(3), "back to your shelf"),
    DB_TXTSTR(KX, LN(4), "A click on the page: its right half on, its left back"),
    DB_TXTSTR(KX, LN(5) + 4, CBOLDON "Your shelf and the library"),
    DB_TXTSTR(KX, LN(6) + 4, CPLAINTEXT "CTRL up, down"),
    DB_TXTSTR(MX, LN(6) + 4, "choose a book"),
    DB_TXTSTR(KX, LN(7) + 4, "RETURN"),
    DB_TXTSTR(MX, LN(7) + 4, "read it (the library: add it)"),
    DB_TXTSTR(KX, LN(8) + 4, "A"),
    DB_TXTSTR(MX, LN(8) + 4, "add it to your shelf"),
    DB_TXTSTR(KX, LN(9) + 4, "DEL"),
    DB_TXTSTR(MX, LN(9) + 4, "take it off your shelf"),
    DB_TXTSTR(KX, LN(10) + 4, "L;  S, ESC"),
    DB_TXTSTR(MX, LN(10) + 4, "the library;  your shelf"),
    DB_TXTSTR(KX, LN(11) + 8, "Your place is kept after a minute"),
    DB_TXTSTR(KX, LN(12) + 8, "on a page, and as you leave the book."),  /* (left of OK) */
    DB_ICON(OK, 28, 158),
    DB_END
};

void help_run(void)
{
    DoDlgBox(&keys);
}
