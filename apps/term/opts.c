/*
 * FujiNet Terminal, record 3: the options dialog, the settings file ("Terminal Prefs"), and the desk accessories
 * for the geos menu. (See term.h.)
 *
 * The dialog edits an opts_t and an emulation: the session's (term.h's opt and emul: OK saves them as Terminal
 * Prefs, the defaults for new phone book entries) or a phone book entry's (saved with the phone book).
 */

#include <geos.h>
#include <string.h>
#include "fujinet.h"
#include "term.h"
#include "termprefs_icon.h"         /* (build/icons: icons/termprefs.txt) */

#define PREFS_NAME "Terminal Prefs"
#define PREFS_CLASS "FujiTerm Prefs V1.0"

/* the dialog: a row per option, clicked to change it */
#define TOP 8
#define BOT 191
#define LEFT 32
#define RIGHT 287
#define ROW0 (TOP + 20)                 /* the first row's top */
#define ROW_H 11
#define NROWS 9
#define VAL_X (LEFT + 132)              /* a value's place */
#define BOX_X (LEFT + 16)               /* a checkbox's */

static opts_t w;                        /* the options as the dialog has them */
static unsigned char w_emul;
static const char *title;
static struct window r;

static void optDraw(void);
static void optClick(void);

static const dlgBoxStr optDialog = {
    DB_SETPOS(1, TOP, BOT, LEFT, RIGHT),
    DB_USRROUT(optDraw),
    DB_OPVEC(optClick),
    DB_ICON(OK, 1, BOT - TOP - 21),
    DB_ICON(CANCEL, (RIGHT - LEFT + 1) / 8 - 7, BOT - TOP - 21),
    DB_END
};

static const char *const labels[NROWS] = {
    "Emulation", "RETURN sends", "DELETE sends", "Bell", "Cursor",
    "Local echo", "LF also goes to the left margin", "Wrap after the last column", "Strip the 8th bit"
};
#define NVALUED 5                       /* rows 0-4 have values, the others are checkboxes */
static const char *const values[] = {      /* (in the order of the settings' values: term.h) */
    "ADM-3A", "VT100", 0,
    "CR", "CR+LF", "LF", 0,
    "DEL", "BS", 0,
    "beep", "flash", "off", 0,
    "block", "underline", 0
};

static void rect(unsigned char top, unsigned char bot, unsigned left, unsigned right, unsigned char pattern)
{
    r.top = top;
    r.bot = bot;
    r.left = left;
    r.right = right;
    InitDrawWindow(&r);
    SetPattern(pattern);
    Rectangle();
}

/* a row's setting, and the field it is in */
static unsigned char *field(unsigned char row)
{
    static unsigned char *const fields[NROWS] = {
        &w_emul, &w.ret, &w.del_bs, &w.bell, &w.cur_ul, &w.echo, &w.lf_cr, &w.wrap, &w.strip
    };
    return fields[row];
}

/* row's value: its name among values[] */
static const char *const *value(unsigned char row)
{
    const char *const *v = values;
    while (row--) {
        while (*v)
            ++v;
        ++v;
    }
    return v;
}

static void drawRow(unsigned char row)
{
    unsigned char y = ROW0 + row * ROW_H;
    const char *const *v;

    if (row < NVALUED) {
        rect(y, y + ROW_H - 3, VAL_X, RIGHT - 8, 0);
        v = value(row);
        PutString((char *)v[*field(row)], y + 7, VAL_X);
        return;
    }
    rect(y, y + 6, BOX_X, BOX_X + 6, 0);
    r.top = y;
    r.bot = y + 6;
    r.left = BOX_X;
    r.right = BOX_X + 6;
    FrameRectangle(0xff);
    if (*field(row))
        rect(y + 2, y + 4, BOX_X + 2, BOX_X + 4, 1);
}

static void optDraw(void)
{
    unsigned char i, y;

    UseSystemFont();
    PutString(CBOLDON, TOP + 12, LEFT + 16);
    PutString((char *)title, TOP + 12, LEFT + 16);
    PutString(CPLAINTEXT, TOP + 12, LEFT + 16);
    for (i = 0; i < NROWS; ++i) {
        y = ROW0 + i * ROW_H;
        PutString((char *)labels[i], y + 7, i < NVALUED ? BOX_X : BOX_X + 12);
        drawRow(i);
    }
    PutString("OK saves these, and the colours (OPTION keys).", ROW0 + NROWS * ROW_H + 9, BOX_X);   /* (opt's) */
}

/* a click on a row: its value goes round, its box is checked or not */
static void optClick(void)
{
    unsigned char row, *f;
    const char *const *v;

    if (mouseData & 0x80)
        return;
    if (mouseYPos < ROW0 || mouseYPos >= ROW0 + NROWS * ROW_H || mouseXPos < LEFT || mouseXPos > RIGHT)
        return;
    row = (mouseYPos - ROW0) / ROW_H;
    f = field(row);
    if (row < NVALUED) {
        v = value(row);
        ++*f;
        if (!v[*f])
            *f = 0;
    } else {
        *f ^= 1;
    }
    drawRow(row);
}

/* the file holds opt as it is */
unsigned char opts_save(void)
{
    struct fileheader *hdr = (struct fileheader *)RXBUF;   /* (free: no connection is being read meanwhile) */
    static const char name[] = PREFS_NAME;

    DeleteFile(name);
    memset(hdr, 0, sizeof(*hdr));
    hdr->n_block.track = (unsigned)name & 0xff;
    hdr->n_block.sector = (unsigned)name >> 8;
    hdr->icon_desc[0] = 0x83;
    hdr->icon_desc[1] = 21;
    hdr->icon_desc[2] = 63 | 0x80;
    memcpy(hdr->icon_pic, termprefs_icon, sizeof(hdr->icon_pic));
    hdr->dostype = 0x83;
    hdr->type = DATA;
    hdr->structure = SEQUENTIAL;
    hdr->load_address = (unsigned)&opt;
    hdr->end_address = (unsigned)&opt + sizeof(opt);
    strcpy(hdr->class_name, PREFS_CLASS);
    return SaveFile(0, hdr);
}

void opts_load(void)
{
    opts_t *in = (opts_t *)RXBUF;

    if (FindFile(PREFS_NAME))
        return;
    if (ReadFile(&dirEntryBuf.n_block, (char *)in, sizeof(opts_t)))
        return;
    if (in->version == OPTS_VERSION)
        opt = *in;
}

/* 1: OK (*o and *e changed: the caller saves them). The colours become the session's as they are now. */
unsigned char opts_dialog(opts_t *o, unsigned char *e, const char *t)
{
    w = *o;
    w_emul = *e;
    title = t;
    if (DoDlgBox(&optDialog) != OK)
        return 0;
    w.hue = opt.hue;
    w.bglum = opt.bglum;
    w.fglum = opt.fglum;
    *o = w;
    *e = w_emul;
    return 1;
}

/* the geos menu: the info item, then the desk accessories on the disk (their names in FREE_RAM, DA_NAMES) */
void da_scan(void)
{
    unsigned char n, i;

    n = FindFTypes(DA_NAMES, DESK_ACC, DA_MAX, 0);
    for (i = 0; i < n; ++i) {
        geosMenu.items[i + 1].name = DA_NAMES + i * 17;
        geosMenu.items[i + 1].type = MENU_ACTION;
        geosMenu.items[i + 1].rest = (void *)da_pick;
    }
    geosMenu.number = (n + 1) | VERTICAL;
}
