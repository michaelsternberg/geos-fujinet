/*
 * FujiNet Terminal: what its parts share. A VLIR program (docs/dev/terminal.md, "Program structure"):
 *   record 0  term.c: the main loop, keys, menus, the screen copy, FujiNet (common/), screen.s
 *   record 1  conn.c, pb.c: connecting (the connect dialog, the devicespec), the phone book
 *             (its screen, its file)
 *   record 3  opts.c, pbedit.c, crypt.c: the options dialog, the desk accessories' names; the phone
 *             book's entry dialog, its saved passwords (the master password)
 *   record 2  emu.c, vt.s built for VT100: the terminal, what arrived; the keys
 *   record 5  lang.c: Terminal Prefs, the user's language's letters
 *   record 6  xfer.c, xfer.s: a file received or sent by XMODEM (in place of the terminal's record meanwhile)
 *   record 8  xask.c: the file and the drive for it, asked first
 *   record 7  atascii.c, atascii.s: the terminal as an Atari (ATASCII), 40 columns, the same functions as records 2
 *             and 4 (its own jump table)
 *   record 4  emu.c, vt.s built for ADM-3A (the same functions: record 0 calls them through the jump table at
 *             the start of either, emujump.s and emucall.s)
 * Records 1 to 4 take turns in the same memory (the overlay area: term.grc's overlaysize, below $6000; the C
 * stack is in FREE_RAM, term.cfg). Record 2 or 4 (the session's emulation) is in while connected: term.c's load()
 * brings them in. Only record 0's
 * code loads a record: code in an overlay that did would be overwritten under itself. The phone book's handlers
 * (record 1) ask record 0 with pb_action instead.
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
enum { E_ADM3A, E_VT100, E_ATASCII };   /* the emulations (ATASCII: 40 columns, the Atari's font) */
/* VT100's character sets: what arrives from 128 on is UTF-8 (the font's upper half the user's language's letters)
   or IBM PC code page 437, a glyph each (ANSI BBSes; the upper half Ice-T's IBM PC glyphs) */
enum { CS_UTF8, CS_IBM };

/* the phone book: "Phone Book", a data file of a header and up to PB_MAX entries (pb.c). While its screen is up
   it's in the screen copy's memory (the terminal's screen starts again when a connection is made) */
#define PB_MAX 23
enum { PW_ASK, PW_NONE, PW_SAVED };     /* the password: asked when connecting, none, saved (encrypted: crypt.c) */
typedef struct {
    char name[17];
    unsigned char kind;                 /* K_CPM, K_TELNET, K_SSH, K_TCP, K_URL */
    char host[48];                      /* host[:port]; K_URL: the devicespec */
    char user[24];
    unsigned char pwmode;
    unsigned char nonce[4];             /* a saved password, encrypted (crypt.c) */
    unsigned char pw[32];
    unsigned char emul;
    unsigned char autologin;            /* telnet: answer the prompts with the user and the password */
    opts_t opts;                        /* this entry's options (the colours too) */
    char prompt[2][9];                  /* auto-login's: the name's, the password's, their last 8 characters at most
                                           (empty: the defaults, ogin: and assword:) */
    unsigned char charset;              /* VT100's characters from 128 on: CS_UTF8, CS_IBM (0 in older entries) */
} pb_entry_t;                           /* 160 bytes */
typedef struct {
    char magic[4];                      /* "FTPB" */
    unsigned char version, count;
    unsigned char salt[16], check[8];   /* the master password's (crypt.c) */
    unsigned char master;               /* there is one */
    unsigned char spare[160 - 31];
} pb_head_t;
#define PB_HEAD ((pb_head_t *)SH_CHR)
#define PB_ENTRY(n) ((pb_entry_t *)(SH_CHR + 160 + (n) * 160))
typedef char pb_entry_is_160_bytes[sizeof(pb_entry_t) == 160 ? 1 : -1];
#if 160 * (PB_MAX + 1) > COLS * ROWS * 2
#error the phone book runs past the screen copy
#endif

/* what the phone book asks record 0 to do (pb_action), for entry pb_sel */
enum { PA_NONE, PA_CONNECT, PA_QUICK, PA_OPTIONS, PA_NEW, PA_EDIT, PA_MASTER, PA_FORGET, PA_KEYS, PA_LANG, PA_RECV,
       PA_SEND, PA_QUIT };          /* (PA_SEND after PA_RECV: term.c's menuXfer) */
/* a password typed in the entry dialog, before it's sealed (record 3) */
extern char pb_newpw[33];
/* entry pb_sel's saved password, opened by record 3 for record 1's pb_prepare (which wipes it); the connection's,
   still sealed, for "send password" (pb_send) */
extern char sess_plain[33];
extern unsigned char sess_saved, sess_nonce[4], sess_pw[32];
extern unsigned char pb_reload;         /* (record 3 left the phone book half changed: record 1 reads it again) */

/* record 0 */
extern unsigned char pb_active;         /* the phone book's screen is up */
/* the session's phone book entry (0xff: none, "connect to..."), and its options changed by the options dialog
   meanwhile: put in the entry when the phone book is read next (pb_load) */
extern unsigned char sess_entry, sess_opts;
extern unsigned char pb_action, pb_sel;
extern unsigned char login_state;       /* telnet auto-login: 1 waiting for login:, 2 for password:, 0 not */
extern char login_user[24], login_pw[33];
extern char login_prompt[2][9];         /* what's answered (pb_prepare: the entry's, or the defaults) */
void back(void);                        /* after a menu item or dialog: the phone book's screen or the terminal's */
void status_text(const char *s);        /* s on the terminal's status line */
extern unsigned char srow[ROWS];
extern unsigned char cur_r, cur_c, cur_attr, wrap_next;
extern unsigned char kind, emul;
extern unsigned char charset;           /* the session's (VT100's: CS_UTF8, CS_IBM) */
extern unsigned char font_cs;           /* the set screen.s's font's upper half has now (record 5's font_load) */
extern opts_t opt, opt_def;              /* the session's options; the defaults (Terminal Prefs) */
extern unsigned bell_at;                /* the bell started (scr_frames | 1), 0 none */
extern unsigned char bell_len;          /* for how many frames */
extern unsigned char skipping;          /* OPTION+C: what arrives is thrown away until the line is quiet */
extern unsigned skip_at;                /* (scr_frames when something last arrived) */
extern unsigned char skip_caret;        /* (the last byte thrown away was a ^) */
extern unsigned char cursor_off;        /* the terminal hid the cursor */
extern char name[40];                   /* for the status line */
extern char line[80];
unsigned char *chr_at(unsigned char r);
unsigned char *atr_at(unsigned char r);
void draw_cell(unsigned char r, unsigned char c, unsigned char inv);
void cursor(unsigned char on);
void colors(void);                      /* opt's (the text moved from a background too close) */
void show_colors(const opts_t *o);      /* o's as they are */
void set_colors(unsigned char bg, unsigned char fg);    /* (screen.s's scr_color, and the pointer's colour) */
/* the user's language (record 5, lang.c, at start-up: FujiNet Prefs' lang): its letters' glyphs in screen.s's font
   from LANG_GLYPH on, their code points, and the keys typed with SELECT for them (emu.c) */
#define LANG_MAX 30
#define LANG_GLYPH 136
extern unsigned char lang_n, lang_key[LANG_MAX];
extern unsigned lang_cp[LANG_MAX];
extern unsigned char lang_437[LANG_MAX];    /* each letter in code page 437, or its plain letter (lang.c) */
/* the language chosen (Terminal Prefs'): "" as FujiNet Prefs' (Headlines, Weather), "en" none, "pl"...; the language
   menu (in the terminal's and the phone book's menus: "as Headlines, Weather", English, the languages) and its items'
   names (lang.c marks the one chosen) */
#define LANG_CHOICES 5
extern char term_lang[3];
extern char lang_names[LANG_CHOICES][20];
extern struct menu langMenu;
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
/* a connection's devicespec into url (a password asked for if pw is 0 and it's SSH); 0 cancelled */
unsigned char make_url(unsigned char k, const char *host, const char *user, const char *pw);
/* the phone book: its screen (the file read), drawn again, its keys and clicks; entry pb_sel made ready to connect
   (url, name, kind, emul, opt; the password asked for), 0 cancelled; the file written (0 OK) */
void pb_show(void);
void pb_redraw(void);
void pb_key(unsigned char k);
void pb_click(void);
unsigned char pb_prepare(void);
void pb_load(void);
void pb_saved(void);                    /* the phone book to be saved (pb_dirty): term.c's poll, record 5's pb_store */
extern unsigned char pb_dirty;
#define PB_NAME "Phone Book"
#define PB_CLASS "FujiTerm Book V1.0"

/* record 3: the options dialog for o and its emulation (*e), 1 if OK; the desk accessories found */
unsigned char opts_dialog(opts_t *o, unsigned char *e, unsigned char *cs, const char *title);
unsigned char pb_edit(unsigned char new);       /* the entry dialog (pbedit.c): pb_sel's, or a new one */
void keys_help(void);                   /* help.c (record 5): help -> keys... */
void choice_box(unsigned char top, unsigned char bot, unsigned left, unsigned right, const char *text);
/* crypt.c: the key (kept until quit); opened, sealed; the master password set or forgotten (1: the phone book is
   to be saved); the connection's saved password typed (tx) */
extern unsigned char master_key[32], pb_have_key;
unsigned char pb_unlock(void);
unsigned char pb_open(const pb_entry_t *e, char *out);
unsigned char pb_seal(pb_entry_t *e, const char *plain);
unsigned char pb_master(void);
unsigned char pb_forget(void);
void pb_send(void);
void da_scan(void);

/* record 5 (lang.c): Terminal Prefs written (0 OK: the defaults, opt_def, and the language), read at start-up
   (opt, term_lang); the language's letters put in the font (Terminal Prefs' language, or FujiNet Prefs'); the
   language menu's item n chosen (saved, loaded) */
unsigned char opts_save(void);
void opts_load(void);
void lang_load(void);
void pb_store(void);                    /* the phone book saved, a message if it failed (record 5: save_data) */
void font_load(void);                   /* the font's upper half for charset (record 5) */
void lang_set(unsigned char n);

/* record 8 (xask.c): an XMODEM transfer's file asked for: sending, chosen from the drive's data files; receiving,
   its name (one already there replaced, if that's wanted); the drive either way. 0 cancelled. Record 6 (xfer.c):
   received and saved, or sent, on that drive, the terminal's screen up (its status line showing how it goes):
   what came of it in line, a second line for the message returned. What record 8 found is record 6's (FARBSS). */
extern char xm_name[17];
extern unsigned char xm_sending, xm_drive;
extern struct tr_se xm_first;
unsigned char xm_ask(unsigned char send);
const char *xm_go(void);

/* record 2 or 4 (emucall.s): what arrived; the emulation reset; what a key (GEOS's keyData) sends */
void term_bytes(const unsigned char *p, unsigned char n);
void term_byte(unsigned char c);
void term_reset(void);
void term_skipped(void);
void term_opts(unsigned char reset);    /* after the options dialog: reset (another emulation) or take them */
void key_send(unsigned char k);
void keypad(void);                      /* the CX-85 numeric keypad in port 2: called each pass */

#endif
