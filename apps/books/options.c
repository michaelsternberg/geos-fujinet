/*
 * FujiNet Books, record 9 (books.h): the options. The reading font (New Century Schoolbook, a sans serif, or GEOS's
 * own with the language's letters), a sample of it under the list; the colours (the colours menu's: a tint, dark
 * mode). A click, or RETURN on the row picked, chooses: at once, and kept in the "Books Prefs" file for next time.
 * ESC or "Done": back to the screen before.
 *
 * A font changes the pages (a page holds more or less): the place being read is kept by its text, so the page
 * screen opens at the same words, on the page that's theirs now (books.py's layout).
 */

#include <geos.h>
#include <string.h>
#include <stdio.h>
#include "ui.h"
#include "books.h"
#include "fontload.h"

#define ROWS 11
#define ROW_FONT 1          /* the fonts' rows: 1 to 3 */
#define ROW_TINT 5          /* the tints': 5 to 9 */
#define ROW_DARK 10
#define BAR_TOP (194 - 12)
#define SAMPLE_Y 166

static struct window listArea = { 33, 33 + ROWS * UI_LINE - 1, 8, 311 };
static ui_list list;
static unsigned char from;
static unsigned doneX;
static unsigned char letters;               /* FujiNet Fonts is on the disk, with the language's font */

static const char *const label[ROWS] = {
    CBOLDON "Reading font" CPLAINTEXT,
    "A book's: New Century Schoolbook",
    "Sans serif",
    "GEOS's own",
    CBOLDON "Colours" CPLAINTEXT,
    "GEOS blue", "Grey", "Sepia", "Amber", "Dark blue",
    "Dark mode: light letters on a dark background",
};

static unsigned char chosen(unsigned char n)
{
    if (n >= ROW_FONT && n < ROW_FONT + 3)
        return opts.font == n - ROW_FONT;
    if (n >= ROW_TINT && n < ROW_TINT + 5)
        return opts.tint == n - ROW_TINT;
    return n == ROW_DARK && opts.dark;
}

static void drawRow(unsigned char n, unsigned char y, unsigned left, unsigned right)
{
    (void)right;
    if (n == 0 || n == ROW_TINT - 1) {
        ui_text(label[n], y, left);
        return;
    }
    ui_rect(y - 6, y, left + 6, left + 12);         /* a box, filled for the choice */
    FrameRectangle(0xff);
    if (chosen(n)) {
        ui_rect(y - 4, y - 2, left + 8, left + 10);
        SetPattern(1);
        Rectangle();
    }
    ui_text(label[n], y, left + 20);
    if (n == ROW_FONT + FONT_SYSTEM)
        ui_text(letters ? ", with your language's letters" : " (FujiNet Fonts isn't on the disk)",
                y, left + 20 + ui_width(label[n]));
}

/* a line in the reading font, under the list */
static void sample(void)
{
    SetPattern(0);
    ui_rect(listArea.bot + 2, BAR_TOP - 2, win.left + 1, win.right - 1);
    Rectangle();
    book_font();
    PutString("The quick brown fox jumps over the lazy dog, 1913.", SAMPLE_Y, TEXT_X + 6);
    UseSystemFont();
}

static void bar(void)
{
    SetPattern(0);
    ui_rect(BAR_TOP, win.bot - 1, win.left + 1, win.right - 1);
    Rectangle();
    doneX = win.left + 6 + ui_width("Done") + 12;
    ui_rect(BAR_TOP, win.bot - 2, win.left + 6, doneX);
    FrameRectangle(0xff);
    ui_text("Done", win.bot - 5, win.left + 12);
    ui_text("Kept for next time.", win.bot - 5, win.right - 4 - ui_width("Kept for next time."));
}

static void choose(unsigned char n)
{
    if (n >= ROW_FONT && n < ROW_FONT + 3) {
        if (opts.font == n - ROW_FONT)
            return;
        opts.font = n - ROW_FONT;
        font_load();
        listOk = 0;                         /* (the details' lines are laid out in it) */
        sample();
    } else if (n >= ROW_TINT && n < ROW_TINT + 5) {
        opts.tint = n - ROW_TINT;
    } else if (n == ROW_DARK) {
        opts.dark ^= 1;
    } else {
        return;
    }
    colours_set();
    ui_list_draw(&list);
    options_save();
    bar();                                  /* (saving's status line is the bar's) */
}

static void done(void)
{
    want = from;
}

static unsigned char key(char k)
{
    if (ui_list_key(&list, k))
        return 1;
    if (UI_KEY_BACK(k)) {
        done();
        return 1;
    }
    return 0;
}

static unsigned char click(void)
{
    if (mouseYPos >= BAR_TOP) {
        if (mouseXPos < doneX)
            done();
        return 1;
    }
    return ui_list_click(&list);
}

void options_open(void)
{
    screenKey = key;
    screenClick = click;
    from = cameFrom && cameFrom != SCR_OPTIONS ? cameFrom : SCR_LIST;
    letters = langNo != 0xff && !FindFile("FujiNet Fonts");
    SetPattern(2);
    ui_rect(UI_MENU_H + 1, 199, 0, 319);
    Rectangle();
    ui_window(&win, "Options");
    ui_list_init(&list, &listArea);
    list.draw = drawRow;
    list.picked = choose;                   /* (ui_list_init leaves them: this record's data is what the last
                                               record left there) */
    list.opened = choose;
    list.count = ROWS;
    list.sel = ROW_FONT + opts.font;
    ui_list_draw(&list);
    sample();
    bar();
}
