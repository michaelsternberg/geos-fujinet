/*
 * FujiNet Terminal, record 3: the options dialog, the settings file ("Terminal Prefs"), and the desk accessories
 * for the geos menu. (See term.h.)
 *
 * The dialog edits an opts_t and an emulation: the session's (term.h's opt and emul: OK saves them in its phone
 * book entry, or as Terminal Prefs, the defaults for new entries) or a phone book entry's. Its colour rows show the
 * colours as they're clicked; afterwards the session's are shown again (colors()).
 */

#include <geos.h>
#include <string.h>
#include "fujinet.h"
#include "screen.h"
#include "term.h"
#include "termprefs_icon.h"         /* (build/icons: icons/termprefs.txt) */

#define PREFS_NAME "Terminal Prefs"
#define PREFS_CLASS "FujiTerm Prefs V1.0"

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

static opts_t w;                        /* the options as the dialog has them */
static unsigned char w_emul, w_session; /* (the session's: opt) */
static void_func old_mouse;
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

/* a choice: its text in a box with a small arrow at its right, clicked to go round its values (both dialogs). The
   frame after the text: a string paints its characters' whole cells, over a frame. */
void choice_box(unsigned char top, unsigned char bot, unsigned left, unsigned right, const char *text)
{
    unsigned char y = (top + bot) >> 1;
    r.top = top;
    r.bot = bot;
    r.left = left;
    r.right = right;
    InitDrawWindow(&r);
    SetPattern(0);
    Rectangle();
    PutString((char *)text, bot - 2, left + 3);
    InitDrawWindow(&r);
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

static void drawRow(unsigned char row)
{
    unsigned char y = ROW0 + row * ROW_H;
    const char *const *v;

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
    rect(y, y + 6, BOX_X, BOX_X + 6, 0);
    r.top = y;
    r.bot = y + 6;
    r.left = BOX_X;
    r.right = BOX_X + 6;
    FrameRectangle(0xff);
    if (*field(row))
        rect(y + 2, y + 4, BOX_X + 2, BOX_X + 4, 1);
}

/* a press on OK or Cancel: the colours that come after it first, so that GEOS draws again what's under the dialog
   in them (its RecoverVector comes after that). No locals: OK and Cancel end the dialog, never coming back here. */
static void optPress(void)
{
    if (!(mouseData & 0x80) && mouseYPos >= BOT - 21) {
        if (w_session && mouseXPos < (LEFT + RIGHT) / 2)
            set_colors(w.hue << 4 | w.bglum, w.fglum);      /* OK: the session's new colours */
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
    for (i = 0; i < NROWS; ++i) {
        y = ROW0 + i * ROW_H;
        PutString((char *)labels[i], y + 7, i < NVALUED ? BOX_X : BOX_X + 12);
        drawRow(i);
    }
    y = ROW0 + R_HUE * ROW_H;           /* "reset", framed as a button (the frame after the text: a string paints its */
    PutString("reset", y + 7, RESET_X + 6);     /* characters' whole cells, over the frame) */
    r.top = y - 1;
    r.bot = y + 9;
    r.left = RESET_X - 1;
    r.right = RIGHT - 8;
    InitDrawWindow(&r);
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
    f = field(row);
    if (row == R_HUE && mouseXPos >= RESET_X) {    /* the colours as at first */
        w.hue = 9;
        w.bglum = 10;
        w.fglum = 4;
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
    if (row >= R_HUE && row < NVALUED)  /* (the colours as they'd be) */
        set_colors(w.hue << 4 | w.bglum, w.fglum);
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

/* 1: OK (*o and *e changed: the caller saves them) */
unsigned char opts_dialog(opts_t *o, unsigned char *e, const char *t)
{
    unsigned char rc;

    w = *o;
    w_emul = *e;
    w_session = o == &opt;
    title = t;
    set_colors(w.hue << 4 | w.bglum, w.fglum);     /* (the colours as the dialog has them: an entry's) */
    rc = DoDlgBox(&optDialog) == OK;
    if (rc) {
        *o = w;
        *e = w_emul;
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
