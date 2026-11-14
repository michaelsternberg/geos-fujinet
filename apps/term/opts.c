/*
 * FujiNet Terminal, record 3: the options dialog, and the desk accessories for the geos menu (the settings file,
 * "Terminal Prefs", is record 5's: lang.c). (See term.h.)
 *
 * The dialog edits an opts_t, an emulation and VT100's character set (Intl: UTF-8, the user's language's letters;
 * ANSI: IBM PC code page 437, for ANSI BBSes; a second box in the emulation's row): the session's (term.h's opt and emul: OK saves them in its phone
 * book entry, or as Terminal Prefs, the defaults for new entries) or a phone book entry's. Its colour rows show the
 * colours as they're clicked; afterwards the session's are shown again (colors()).
 */

#include <geos.h>
#include <string.h>
#include "fujinet.h"
#include "screen.h"
#include "term.h"


/* the dialog: a row per option, clicked to change it */
#define TOP 8
#define BOT 191
#define LEFT 32
#define RIGHT 287
#define ROW0 (TOP + 16)                 /* the first row's top */
#define ROW_H 12
#define NROWS 12
#define VAL_X (LEFT + 132)              /* a value's place */
#define RESET_X (RIGHT - 42)            /* the colour row's "reset" (the colours as at first) */
#define BOX_X (LEFT + 16)               /* a checkbox's */
#define CS_X (RIGHT - 63)               /* the character set's box, in the emulation's row (on a byte: grey()) */

static opts_t w;                        /* the options as the dialog has them */
static unsigned char w_emul, w_cs, w_session; /* (the session's: opt) */
static void_func old_mouse;
static const char *title;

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
    "Emulation", "RETURN sends", "DELETE sends", "Bell", "Cursor", "Colour", "Background", "Text",
    "Local echo", "LF also goes to the left margin", "Wrap after the last column", "Strip the 8th bit"
};
#define NVALUED 8                       /* rows 0-7 have values, the others are checkboxes */
#define R_HUE 5                         /* the colour rows: GTIA's hue, the brightness of the background, the text */
#define R_BG 6
#define R_FG 7
static const char *const hues[16] = {
    "grey", "gold", "orange", "red-orange", "pink", "purple", "purple-blue", "blue",
    "blue", "light blue", "turquoise", "green-blue", "green", "yellow-green", "orange-green", "light orange"
};
static const char *const values[] = {      /* (in the order of the settings' values: term.h) */
    "ADM-3A", "VT100", "ATASCII", 0,
    "CR", "CR+LF", "LF", 0,
    "DEL", "BS", 0,
    "beep", "flash", "off", 0,
    "block", "underline", 0
};

/* (the colours' steps: here, their only user, not in record 0) */
static unsigned char too_close(unsigned char a, unsigned char b)
{
    return (unsigned char)(a - b + 5) < 11;
}

/* a brightness stepped (by step, -2 or 2) past those too close to other's */
static void step_lum(unsigned char *v, unsigned char other, signed char step)
{
    do
        *v = (*v + step) & 15;
    while (too_close(*v, other));
}

static void reset_colors(opts_t *o)
{
    o->hue = 9;                         /* (GEOS's: blue, dark text on light) */
    o->bglum = 10;
    o->fglum = 4;
}

/* a choice: its text in a box with a small arrow at its right, clicked to go round its values (both dialogs). The
   frame after the text: a string paints its characters' whole cells, over a frame. */
void choice_box(unsigned char top, unsigned char bot, unsigned left, unsigned right, const char *text)
{
    unsigned char y = (top + bot) >> 1;
    ui_rect(top, bot, left, right);
    SetPattern(0);
    Rectangle();
    PutString((char *)text, bot - 2, left + 3);
    ui_rect(top, bot, left, right);
    FrameRectangle(0xff);
    right -= 6;                         /* the arrow, pointing right */
    VerticalLine(0xff, y - 2, y + 2, right);
    VerticalLine(0xff, y - 1, y + 1, right + 1);
    VerticalLine(0xff, y, y, right + 2);
}

/* a row's setting, and the field it is in */
static unsigned char *field(unsigned char row)
{
    static unsigned char *const fields[NROWS] = {
        &w_emul, &w.ret, &w.del_bs, &w.bell, &w.cur_ul, &w.hue, &w.bglum, &w.fglum,
        &w.echo, &w.lf_cr, &w.wrap, &w.strip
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

static void grey(unsigned char top, unsigned char bot, unsigned char from, unsigned char to);

static void drawRow(unsigned char row)
{
    unsigned char y = ROW0 + row * ROW_H;
    const char *const *v;

    if (!row) {                         /* the emulation, and VT100's character set (greyed for the others) */
        choice_box(y - 1, y + 9, VAL_X - 3, CS_X - 4, value(0)[w_emul]);
        choice_box(y - 1, y + 9, CS_X, RIGHT - 8, w_cs ? "ANSI" : "Intl");
        if (w_emul != E_VT100)
            grey(y - 1, y + 9, CS_X >> 3, (RIGHT - 8) >> 3);
        return;
    }
    if (row < NVALUED) {
        if (row == R_HUE) {
            strcpy(line, hues[w.hue]);
        } else if (row > R_HUE) {       /* brightness 0-7 (GTIA's even steps) */
            strcpy(line, "brightness 0");
            line[11] += *field(row) >> 1;
        } else {
            v = value(row);
            strcpy(line, v[*field(row)]);
        }
        choice_box(y - 1, y + 9, VAL_X - 3, row == R_HUE ? RESET_X - 4 : RIGHT - 8, line);    /* (not "reset") */
        return;
    }
    ui_checkbox(y, BOX_X, *field(row));
}

/* The rows ATASCII ignores (RETURN and DELETE send its own codes; LF, wrap and strip are VT100's and ADM-3A's:
   stripping would lose its inverse), greyed when it's the emulation and not clicked: the row's pixels thinned to a
   checkerboard straight in GEOS's screen ($A038, 40 bytes a line), as GEOS has no grey text */
#define ATASCII_IGNORES (1 << 1 | 1 << 2 | 1 << 9 | 1 << 10 | 1 << 11)
#define SCREEN ((unsigned char *)0xa038)

static unsigned char ignored(unsigned char row)
{
    return w_emul == E_ATASCII && (ATASCII_IGNORES >> row & 1);
}

static void grey(unsigned char top, unsigned char bot, unsigned char from, unsigned char to)
{
    unsigned char y, x, *p;
    for (y = top; y <= bot; ++y) {
        p = SCREEN + y * 40u;
        for (x = from; x <= to; ++x)
            p[x] &= y & 1 ? 0xaa : 0x55;
    }
}

/* a row whole: its label and value (or box), greyed if ATASCII ignores it */
static void fullRow(unsigned char row)
{
    unsigned char y = ROW0 + row * ROW_H;
    ui_rect(y - 1, y + 9, LEFT + 8, row == R_HUE ? RESET_X - 2 : RIGHT - 8);
    SetPattern(0);
    Rectangle();
    PutString((char *)labels[row], y + 7, row < NVALUED ? BOX_X : BOX_X + 12);
    drawRow(row);
    if (ignored(row))
        grey(y - 1, y + 9, (LEFT + 8) >> 3, (RIGHT - 8) >> 3);
}

/* a press on OK or Cancel: the colours that come after it first, so that GEOS draws again what's under the dialog
   in them (its RecoverVector comes after that). No locals: OK and Cancel end the dialog, never coming back here. */
static void optPress(void)
{
    if (!(mouseData & 0x80) && mouseYPos >= BOT - 21) {
        if (w_session && mouseXPos < (LEFT + RIGHT) / 2)
            show_colors(&w);                                /* OK: the session's new colours */
        else
            colors();                                       /* Cancel, or an entry's: as before */
    }
    old_mouse();
}

/* (appMain, once: the dialog's mouseVector, CheckClickPos, hooked; GEOS puts back the program's appMain and
   mouseVector when the dialog ends) */
static void optHook(void)
{
    old_mouse = mouseVector;
    mouseVector = optPress;
    appMain = 0;
}

static void optDraw(void)
{
    unsigned char i, y;

    UseSystemFont();
    PutString(CBOLDON, TOP + 12, LEFT + 16);
    PutString((char *)title, TOP + 12, LEFT + 16);
    PutString(CPLAINTEXT, TOP + 12, LEFT + 16);
    appMain = optHook;                  /* (DoIcons sets mouseVector after this: hooked from the main loop) */
    for (i = 0; i < NROWS; ++i)
        fullRow(i);
    y = ROW0 + R_HUE * ROW_H;           /* "reset", framed as a button (the frame after the text: a string paints its */
    PutString("reset", y + 7, RESET_X + 6);     /* characters' whole cells, over the frame) */
    ui_rect(y - 1, y + 9, RESET_X - 1, RIGHT - 8);
    FrameRectangle(0xff);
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
    if (ignored(row))                   /* (greyed: ATASCII's) */
        return;
    f = field(row);
    if (!row && mouseXPos >= CS_X) {    /* the character set (VT100's) */
        if (w_emul == E_VT100) {
            w_cs ^= 1;
            drawRow(0);
        }
        return;
    }
    if (row == R_HUE && mouseXPos >= RESET_X) {    /* the colours as at first */
        reset_colors(&w);
        drawRow(R_BG);
        drawRow(R_FG);
    } else if (row == R_HUE) {
        w.hue = (w.hue + 1) & 15;
    } else if (row == R_BG) {           /* (never as bright as the text, nor the text as the background) */
        step_lum(&w.bglum, w.fglum, 2);
    } else if (row == R_FG) {
        step_lum(&w.fglum, w.bglum, 2);
    } else if (row < NVALUED) {
        v = value(row);
        ++*f;
        if (!v[*f])
            *f = 0;
    } else {
        *f ^= 1;
    }
    drawRow(row);
    if (!row)                           /* another emulation: the rows ATASCII ignores greyed, or not */
        for (row = 1; row < NROWS; ++row)
            if (ATASCII_IGNORES >> row & 1)
                fullRow(row);
    if (row >= R_HUE && row < NVALUED)  /* (the colours as they'd be) */
        show_colors(&w);
}

/* 1: OK (*o, *e and *cs changed: the caller saves them) */
unsigned char opts_dialog(opts_t *o, unsigned char *e, unsigned char *cs, const char *t)
{
    unsigned char rc;

    w = *o;
    w_emul = *e;
    w_cs = *cs;
    w_session = o == &opt;
    title = t;
    show_colors(&w);                    /* (the colours as the dialog has them: an entry's) */
    rc = DoDlgBox(&optDialog) == OK;
    if (rc) {
        *o = w;
        *e = w_emul;
        *cs = w_cs;
    }
    colors();                           /* the session's */
    return rc;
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
