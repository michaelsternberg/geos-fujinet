/*
 * FujiNet Terminal, record 5: help -> keys..., a dialog of the keys the terminal adds to the Atari's (emu.c's
 * key_send, term.c's colour and menu keys). The rows are a table: more characters (the diacritics) go in its first
 * part.
 */

#include <geos.h>
#include "term.h"

#define TOP 8
#define BOT 191                         /* (17 rows) */
#define LEFT 24
#define RIGHT 295
#define ROW0 (TOP + 24)                 /* the first row's top */
#define ROW_H 9
#define KEY_X (LEFT + 12)               /* the keys */
#define WHAT_X (LEFT + 130)             /* what they do */

typedef struct {
    const char *key, *what;             /* what 0: a heading */
} row_t;

static const row_t rows[] = {
    { "Characters the keyboard lacks", 0 },
    { "OPTION+[  (or CTRL+9)", "{" },
    { "OPTION+]  (or CTRL+0)", "}" },
    { "OPTION+'  (or CTRL+7)", "`" },
    { "OPTION+^", "~" },
    { "Your language (file -> language)", 0 },
    { "SELECT+letter", "its letter (SHIFT: capital)" },
    { "  Polish: SELECT+x", "z with acute (z: dot)" },     /* (the keys not the letter's own) */
    { "  Czech: SELECT+2, ;", "e with caron, u with ring" },
    { "Sending", 0 },
    { "OPTION+C", "^C, skipping what's left" },
    { "CTRL+1 to 4", "PF1 to PF4 (VT100)" },
    { "CTRL+RETURN", "LF" },
    { "SHIFT+DELETE", "the other of DEL and BS" },
    { "The terminal", 0 },
    { "HELP or OPTION+M", "the menu" },
    { "OPTION+up, down", "phone book: move the entry" },
};
#define NROWS (sizeof(rows) / sizeof(rows[0]))

static void keysDraw(void);

static const dlgBoxStr keysDialog = {
    DB_SETPOS(1, TOP, BOT, LEFT, RIGHT),
    DB_USRROUT(keysDraw),
    DB_ICON(OK, (RIGHT - LEFT + 1) / 8 - 7, 4),
    DB_END
};

static void keysDraw(void)
{
    unsigned char i, y;
    const row_t *r;

    UseSystemFont();
    PutString(CBOLDON "Keys" CPLAINTEXT, TOP + 14, KEY_X);
    for (i = 0, r = rows; i < NROWS; ++i, ++r) {
        y = ROW0 + i * ROW_H + 7;
        if (!r->what) {
            PutString(CBOLDON, y, KEY_X - 6);
            PutString((char *)r->key, y, KEY_X - 6);
            PutString(CPLAINTEXT, y, KEY_X - 6);
        } else {
            PutString((char *)r->key, y, KEY_X);
            PutString((char *)r->what, y, WHAT_X);
        }
    }
}

void keys_help(void)
{
    DoDlgBox(&keysDialog);
}
