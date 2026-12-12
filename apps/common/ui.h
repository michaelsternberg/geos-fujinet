/*
 * FujiNet for GEOS: shared screen pieces, so that the FujiNet apps look like DeskTop and geoWrite
 * (system font, GEOS patterns, standard menus and dialog boxes)
 */

#ifndef UI_H
#define UI_H

#include <geos.h>

#define mouseXPos (*(unsigned *)0x3a)
#define mouseYPos (*(unsigned char *)0x3c)

#include "platform.h"     /* FREE_RAM: where the apps' downloads go */

#define UI_LINE 10          /* text line height of the system font */
#define UI_MENU_H 15        /* menu bar */
/* Esc: the Atari's Esc key is GEOS's KEY_LARROW there (geos-atari's keyboard: the C64's <- key), KEY_ESC elsewhere */
#define UI_KEY_BACK(k) ((k) == KEY_ESC || (k) == KEY_LARROW)

/* the desktop: GEOS's background pattern below the menu bar */
void ui_background(void);
/* a white window with a frame and a bold title in a title bar, returns the inside's first text baseline */
unsigned char ui_window(struct window *w, const char *title);
/* clear the inside of a window (below its title bar) */
void ui_clear(struct window *w);
/* the font for the text below: NULL (the default) the system font; one with the same ASCII and more from code 128
   (the Headlines and Weather apps' GEOS-1 font, tools/mkfont.py) */
void ui_font(struct fontdesc *font);
/* text at a baseline */
void ui_text(const char *s, unsigned char y, unsigned x);
/* text cut to a width in pixels (with "..." if cut) */
void ui_text_fit(const char *s, unsigned char y, unsigned x, unsigned width);
/* text word-wrapped to a width, from baseline y, lines `step` apart, at most maxlines; returns the lines used */
unsigned char ui_wrap(const char *s, unsigned char y, unsigned x, unsigned width, unsigned char step,
                      unsigned char maxlines);
/* the same, its lines first..last-1 only (the first of them at y), for a page that scrolls; returns all its lines
   (first = last = 0: counts them, draws nothing) */
unsigned char ui_wrap_part(const char *s, unsigned char first, unsigned char last, unsigned char y, unsigned x,
                           unsigned width, unsigned char step, unsigned char maxlines);
/* a centred status line in the window's bottom line */
void ui_status(struct window *w, const char *s);

/* dialog boxes */
void ui_error(const char *what);            /* what failed, and FujiNet's error (fn_error) */
/* a request to the apps' server failed: what failed, the server's host (from N:HTTPS://host[:port]), FujiNet's
   error (common/uinet.c) */
void ui_net_error(const char *what, const char *server);
/* (ui.c's) FujiNet's error (fn_error) as a line of text */
const char *ui_fn_reason(void);
void ui_message(const char *l1, const char *l2);
void ui_about(const char *name, const char *l2);
/* text input, returns 0 if cancelled */
unsigned char ui_ask(const char *prompt, char *buf, unsigned char len);
/* a password into buf (len characters at most, buf's text to start with) under a prompt line, as asterisks unless
   "Show password" is checked (common/password.c); returns 0 if cancelled */
#define UI_PASS_MAX 64
unsigned char ui_ask_password(const char *prompt, char *buf, unsigned char len);

/* a list in a window: rows of the system font, a click selects (inverts) a row and calls back */
typedef struct {
    struct window area;         /* where the rows are */
    unsigned char rows;         /* rows that fit */
    unsigned char count;        /* items */
    unsigned char top;          /* first item shown */
    unsigned char sel;          /* selected item or 0xff */
    const char *(*item)(unsigned char n);   /* text of an item */
    void (*picked)(unsigned char n);        /* a click on an item, n is 0xff for no item */
    void (*opened)(unsigned char n);        /* a double click */
    /* or the program draws a row itself (columns, a box...): item n at baseline y, between left and right */
    void (*draw)(unsigned char n, unsigned char y, unsigned left, unsigned right);
} ui_list;

void ui_list_init(ui_list *l, struct window *area);
void ui_list_draw(ui_list *l);
/* a scroll bar in the area's right 11 pixels, as the list's: its arrows and a thumb for the part shown (of
   total, from at: pixels; common/uibar.c) */
void ui_scrollbar(const struct window *a, unsigned shown, unsigned total, unsigned at);
void ui_list_scroll(ui_list *l, signed char by);
/* call from otherPressVec: returns 1 if the click was in the list (or its scroll bar) */
unsigned char ui_list_click(ui_list *l);
/* call from keyVector with keyData: cursor up/down (or - =, the keys without CTRL) select, RETURN opens; returns 1
   if used */
unsigned char ui_list_key(ui_list *l, char key);

/* set a menu's size from its items' text (system font), as the GEOS Kernal lays them out */
void ui_menu_fit(struct menu *m);
/* the menu bar's menus fitted again, after their items changed (call it with the menus closed) */
void ui_menu_layout(struct menu *main);
/* the standard main menu bar from a menu whose items are "geos", "file"...: fitted, drawn, active */
void ui_menu(struct menu *main);
/* text width in the current font */
unsigned ui_width(const char *s);
/* (ui.c and uilist.c) GEOS's drawing window, InitDrawWindow */
void ui_rect(unsigned char top, unsigned char bot, unsigned left, unsigned right);
/* a checkbox (7 pixels square) with its top left at y, x: checked (on) or not */
void ui_checkbox(unsigned char y, unsigned x, unsigned char on);
/* (ui.c's, for uiwrap.c) the text's font set; a character's width (style codes: none, ui_bold set by them) */
void ui_use_font(void);
unsigned char ui_char_width(char c);
extern unsigned char ui_bold;

/* the text scrap (for geoWrite's paste): returns 0 on success */
unsigned char ui_put_text_scrap(const char *text, unsigned len);

#endif
