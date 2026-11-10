/*
 * FujiNet Terminal: what its parts share. A VLIR program (docs/terminal.md, "Program structure"):
 *   record 0  term.c: the main loop, keys, menus, the screen copy, FujiNet (common/), screen.s
 *   record 1  conn.c: connecting (the connect dialog, the devicespec, the password dialog); the phone book later
 *   record 2  emu.c:  the terminal, what arrived a byte at a time
 * Records 1 and 2 take turns in the same memory (the overlay area: term.grc's overlaysize, below $6000; the C
 * stack is in FREE_RAM, term.cfg). Record 2 is in while connected: term.c's load() brings them in.
 */

#ifndef TERM_H
#define TERM_H

#include "ui.h"

#define COLS 80
#define ROWS 24
#define STATUS_ROW 24

/* scr_attr's bits */
#define A_INVERSE 1
#define A_UNDERLINE 2

/* FREE_RAM: the characters and attributes of the 24 rows (in slots: shadow row r is slot srow[r], turned round by
   scrolling as screen.s turns the screen's rows round), and what was read from N:; the C stack after screen.s's
   display list at $7000 (term.cfg) */
#define SH_CHR ((unsigned char *)FREE_RAM)
#define SH_ATR (SH_CHR + COLS * ROWS)
#define RXBUF (SH_ATR + COLS * ROWS)
#define RXMAX 255
/* the devicespec: in the receive buffer, which is free while connecting */
#define url ((char *)RXBUF)
#define URL_SIZE 256
#if COLS * ROWS * 2 + 256 > 0x1000
#error the screen copy runs into the display list
#endif

enum { K_NONE, K_CPM, K_TELNET, K_SSH, K_TCP, K_URL };

/* record 0 */
extern unsigned char srow[ROWS];
extern unsigned char cur_r, cur_c, cur_attr, wrap_next;
extern unsigned char kind;
extern unsigned char cursor_off;        /* the terminal hid the cursor */
extern char name[40];                   /* for the status line */
extern char line[64];
unsigned char *chr_at(unsigned char r);
unsigned char *atr_at(unsigned char r);
void draw_cell(unsigned char r, unsigned char c, unsigned char inv);
void scroll_up(unsigned char top, unsigned char bot);

/* record 1: what was typed in the connect dialog made into url and name (kind too); 0 nothing to connect to (a
   message said why, or it was cancelled) */
unsigned char conn_ask(void);

/* record 2 */
void term_byte(unsigned char c);
void term_reset(void);

#endif
