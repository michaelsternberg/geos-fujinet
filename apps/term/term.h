/*
 * FujiNet Terminal: what its parts share. A VLIR program (docs/terminal.md, "Program structure"):
 *   record 0  term.c: the main loop, keys, menus, the screen copy, FujiNet (common/), screen.s
 *   record 1  conn.c, opts.c: connecting (the connect dialog, the devicespec, the password dialog), the options
 *             dialog and file, the desk accessories' names; the phone book later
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
/* FREE_RAM ($6000-$7FFF): the screen copy and RXBUF ($6000-$6FFF), screen.s's display list ($7000-$725F), the desk
   accessories' names ($7280), the C stack ($7400-$77FF) and the program's C files' zeroed data (FARBSS, $7800-$7FFF;
   term.cfg) */
#define DA_MAX 8
#define DA_NAMES ((char *)0x7280)

/* the options (opts.c: the dialog, the file "Terminal Prefs") */
#define OPTS_VERSION 2                  /* (1 had a key click: an old file is ignored) */
typedef struct {
    unsigned char version;
    unsigned char ret;                  /* RETURN sends 0 CR, 1 CR LF, 2 LF */
    unsigned char del_bs;               /* DELETE sends BS (SHIFT+DELETE DEL), not DEL */
    unsigned char bell;                 /* 0 beep, 1 flash, 2 nothing */
    unsigned char cur_ul;               /* the cursor an underline, not a block */
    unsigned char echo;                 /* what's typed is shown too */
    unsigned char lf_cr;                /* a received LF goes to the left margin too */
    unsigned char wrap;                 /* after the last column, the next line (VT100: as the host leaves DECAWM) */
    unsigned char strip;                /* the 8th bit of what arrives taken off */
    unsigned char hue, bglum, fglum;    /* the colours */
} opts_t;

enum { K_NONE, K_CPM, K_TELNET, K_SSH, K_TCP, K_URL };
enum { E_ADM3A, E_VT100 };              /* the emulations */

/* record 0 */
extern unsigned char srow[ROWS];
extern unsigned char cur_r, cur_c, cur_attr, wrap_next;
extern unsigned char kind, emul;
extern opts_t opt;
extern unsigned bell_at;                /* the bell started (scr_frames | 1), 0 none */
extern unsigned char bell_len;          /* for how many frames */
extern unsigned char skipping;          /* OPTION+C: what arrives is thrown away until the line is quiet */
extern unsigned skip_at;                /* (scr_frames when something last arrived) */
extern unsigned char skip_caret;        /* (the last byte thrown away was a ^) */
extern unsigned char cursor_off;        /* the terminal hid the cursor */
extern char name[40];                   /* for the status line */
extern char line[64];
unsigned char *chr_at(unsigned char r);
unsigned char *atr_at(unsigned char r);
void draw_cell(unsigned char r, unsigned char c, unsigned char inv);
void cursor(unsigned char on);
void colors(void);
extern struct menu geosMenu;            /* its items after the first: the desk accessories (da_scan) */
void da_pick(void);                     /* (shadow.s: a desk accessory's menu item, its number in A) */
extern unsigned char da_item;
void da_run(void);
void scroll_up(unsigned char top, unsigned char bot);
void tx(const unsigned char *p, unsigned char n);       /* to the host with the keys */
/* shadow.s: cells sh_from..sh_to-1 of row sh_row drawn from the copy */
extern unsigned char sh_row, sh_from, sh_to;
void sh_draw(void);

/* record 1: what was typed in the connect dialog made into url and name (kind too); 0 nothing to connect to (a
   message said why, or it was cancelled) */
unsigned char conn_ask(void);
/* the options dialog, 1 if OK (saved); the file read at start-up; the desk accessories found */
unsigned char opts_dialog(void);
void opts_load(void);
void da_scan(void);

/* record 2: what arrived; the emulation reset; what a key (GEOS's keyData) sends */
void term_bytes(const unsigned char *p, unsigned char n);
void term_byte(unsigned char c);
void term_reset(void);
void term_skipped(void);
void term_opts(unsigned char reset);    /* after the options dialog: reset (another emulation) or take them */
void key_send(unsigned char k);
void keypad(void);                      /* the CX-85 numeric keypad in port 2: called each pass */

#endif
