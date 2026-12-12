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
#define LN(n) (14 + 10 * (n))

static const dlgBoxStr keys = {
    DB_SETPOS(1, 8, 191, 16, 303),       /* (its shadow 8 lines below: on the screen, 200 lines) */
    DB_TXTSTR(KX, LN(0), CBOLDON "Reading a book"),
    DB_TXTSTR(KX, LN(1), CPLAINTEXT "SPACE, -> (*), N"),
    DB_TXTSTR(MX, LN(1), "the next page (a click: right half)"),
    DB_TXTSTR(KX, LN(2), "<- (+), P"),
    DB_TXTSTR(MX, LN(2), "the page before (left half)"),
    DB_TXTSTR(KX, LN(3), "RETURN"),
    DB_TXTSTR(MX, LN(3), "its picture (or a click on it)"),
    DB_TXTSTR(KX, LN(4), "C;  G"),
    DB_TXTSTR(MX, LN(4), "contents;  go to a page or a percent"),
    DB_TXTSTR(KX, LN(5), "B;  M"),
    DB_TXTSTR(MX, LN(5), "bookmarks;  mark this page"),
    DB_TXTSTR(KX, LN(6), "ESC"),
    DB_TXTSTR(MX, LN(6), "back to your shelf"),
    DB_TXTSTR(KX, LN(7) + 3, CBOLDON "Your shelf and the library"),
    DB_TXTSTR(KX, LN(8) + 3, CPLAINTEXT "up, down (- =)"),
    DB_TXTSTR(MX, LN(8) + 3, "choose a book;  SHIFT too: a page"),
    DB_TXTSTR(KX, LN(9) + 3, "OPTION A-Z"),
    DB_TXTSTR(MX, LN(9) + 3, "the first title or author with that letter"),
    DB_TXTSTR(KX, LN(10) + 3, "O, RETURN"),
    DB_TXTSTR(MX, LN(10) + 3, "open it (the library: add it)"),
    DB_TXTSTR(KX, LN(11) + 3, "A;  B, DEL"),
    DB_TXTSTR(MX, LN(11) + 3, "add it to your shelf;  return it"),
    DB_TXTSTR(KX, LN(12) + 3, "C;  L;  S, ESC"),
    DB_TXTSTR(MX, LN(12) + 3, "its cover;  the library;  your shelf"),
    DB_TXTSTR(KX, LN(13) + 3, "T;  U"),
    DB_TXTSTR(MX, LN(13) + 3, "by title or by author;  one author's"),
    DB_TXTSTR(KX, LN(14) + 6, CBOLDON "A picture" CPLAINTEXT "   - =: up, down;  T, B;  ESC: back"),
    DB_TXTSTR(KX, LN(15) + 6, "Contents, bookmarks: J, M, D, B"),  /* (left of OK) */
    DB_ICON(OK, 28, 166),
    DB_END
};

void help_run(void)
{
    DoDlgBox(&keys);
}
