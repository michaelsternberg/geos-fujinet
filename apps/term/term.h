/*
 * FujiNet Terminal: what its parts share. A VLIR program (docs/terminal.md, "Program structure"):
 *   record 0  term.c: the main loop, keys, menus, the screen copy, FujiNet (common/), screen.s
 *   record 1  conn.c: connecting (the connect dialog, the devicespec, the password dialog); the phone book later
 *   record 2  emu.c, vt.s: the terminal (VT100, ADM-3A), what arrived; the keys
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

/* FREE_RAM: the glyphs (screen.s's font: ASCII, line drawing) and attributes of the 24 rows (in slots: shadow row r is slot srow[r], turned round by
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
enum { E_ADM3A, E_VT100 };              /* the emulations */

/* record 0 */
extern unsigned char srow[ROWS];
extern unsigned char cur_r, cur_c, cur_attr, wrap_next;
extern unsigned char kind, emul;
extern unsigned bell_at;                /* the bell's tone started (scr_frames | 1), 0 none */
extern unsigned char del_bs;            /* DELETE sends BS (SHIFT+DELETE DEL), not DEL */
extern unsigned char skipping;          /* OPTION+C: what arrives is thrown away until the line is quiet */
extern unsigned skip_at;                /* (scr_frames when something last arrived) */
extern unsigned char skip_caret;        /* (the last byte thrown away was a ^) */
extern unsigned char cursor_off;        /* the terminal hid the cursor */
extern char name[40];                   /* for the status line */
extern char line[64];
unsigned char *chr_at(unsigned char r);
unsigned char *atr_at(unsigned char r);
void draw_cell(unsigned char r, unsigned char c, unsigned char inv);
void scroll_up(unsigned char top, unsigned char bot);
void tx(const unsigned char *p, unsigned char n);       /* to the host with the keys */
/* shadow.s: cells sh_from..sh_to-1 of row sh_row drawn from the copy */
extern unsigned char sh_row, sh_from, sh_to;
void sh_draw(void);

/* record 1: what was typed in the connect dialog made into url and name (kind too); 0 nothing to connect to (a
   message said why, or it was cancelled) */
unsigned char conn_ask(void);

/* record 2: what arrived; the emulation reset; what a key (GEOS's keyData) sends */
void term_bytes(const unsigned char *p, unsigned char n);
void term_byte(unsigned char c);
void term_reset(void);
void term_skipped(void);
void key_send(unsigned char k);
void keypad(void);                      /* the CX-85 numeric keypad in port 2: called each pass */

#endif
