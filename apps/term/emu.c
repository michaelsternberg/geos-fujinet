/*
 * FujiNet Terminal, record 2: the terminal, what arrived (term_bytes), and the keys (key_send). (See term.h.)
 * Runs of printable characters go through vt.s's emu_text; everything else a byte at a time through the
 * emulation's parser here.
 *
 * VT100 (with the VT102 editing codes every "vt100" terminfo user expects), what vttest's first screens, vi, nano,
 * less, top and htop use:
 *   controls  BEL BS HT LF VT FF CR SO SI CAN SUB ESC (also inside an escape sequence, as a VT100 does)
 *   ESC       7 8 (save, restore the cursor) D M E (index, reverse index, next line) H (tab stop) c (reset)
 *             ( ) B/A/0 (G0/G1: ASCII or line drawing) # 8 (screen of E's) Z (identify) = > (keypad, taken)
 *             ] ... BEL or ESC \ (xterm's title: dropped); others with intermediates (ESC % G...): dropped
 *   CSI       A B C D H f (cursor) J K (erase) L M @ P X (insert, delete lines; insert, delete, erase characters)
 *             m (0 normal, 4 underline, 7 inverse, 24 27 off; bold, blink and colours taken and not shown, but an
 *               ANSI BBS's background colour as inverse)
 *             r (scrolling region) h l (? 1 cursor keys, ? 3 132 columns (only clears), ? 6 origin, ? 7 autowrap,
 *             ? 25 cursor; 4 insert, 20 newline)
 *             c (attributes: VT100 with no options) n (5 status, 6 cursor position) g (tab stops)
 *             s u (save, restore the cursor) d G ` (row, column) E F (lines down, up) S T (scroll)
 *   The cursor stays in the last column after writing there; the next character (autowrap on) goes on the next line.
 *   UTF-8 is taken (a character a cell, in the nearest glyph: below).
 *
 * ADM-3A (Lear Siegler), what CP/M programs and the "adm3a" terminfo entry expect, with the Kaypro and ADM-31
 * extras CP/M programs often use:
 *   CR, LF (down, scrolling at the bottom), BS / ^H left, ^K up, ^L right, TAB, ^Z clear the screen, ^^ home,
 *   ESC = row+32 col+32  the cursor to row, col
 *   ESC T, ^X  clear to the end of the line      ESC Y, ^W  clear to the end of the screen     ESC *  clear screen
 *   ESC E  insert a line                          ESC R  delete a line
 *   ESC B n / ESC C n  attribute n on / off: 0 inverse, 3 underline, 4 the cursor (B4 shows it, C4 hides it);
 *                      1 (half bright) and 2 (blinking) are taken and ignored
 * Writing in the last column leaves the cursor there too: programs installed for an ADM-3A with its AUTO NEW LINE
 * switch off (WordStar writes a mark in the bottom right corner, which mustn't scroll) and the "adm3a" terminfo
 * entry's auto margin ("am") both work. VT100 sequences (ESC [ ... final letter) are dropped: hosts send some
 * whatever TERM says (bash's ESC [ ? 2004 h).
 */

#include <geos.h>
#include <string.h>
#include <stdlib.h>
#include "fujinet.h"
#include "screen.h"
#include "term.h"

#ifndef KBCODE                          /* (a test harness on a PC has its own) */
#define KBCODE (*(volatile unsigned char *)0xd209)
#define AUDF1 (*(volatile unsigned char *)0xd200)
#define AUDC1 (*(volatile unsigned char *)0xd201)
#define POT3 (*(volatile unsigned char *)0xd203)
#define POTGO (*(volatile unsigned char *)0xd20b)
#define TRIG1 (*(volatile unsigned char *)0xd011)
#define PORTA (*(volatile unsigned char *)0xd300)
#define CONSOL (*(volatile unsigned char *)0xd01f)  /* START, SELECT, OPTION: 0 down (bits 0-2) */
#endif

/* Built twice for the program (term.h): -DEMU_VT, record 2, VT100 only; -DEMU_ADM, record 4, ADM-3A only (their
   public names given a prefix each: the Makefile). Neither (the PC test harness): both, chosen by emul. */
#if defined(EMU_VT)
#define VT 1
#elif defined(EMU_ADM)
#define VT 0
#else
#define VT (emul == E_VT100)
#endif
#if defined(EMU_VT) || defined(EMU_ADM)
#pragma warn (unreachable-code, off)    /* (the other emulation's branches, dropped) */
#endif

/* vt.s */
unsigned char __fastcall__ emu_text(const unsigned char *p, unsigned char n);
extern unsigned char emu_gfx;

enum { S_GROUND, S_ESC, S_CSI, S_CHARSET, S_HASH, S_OSC, S_OSC_ESC, S_ESC_INTER,
       S_ROW, S_COL, S_ATTR_ON, S_ATTR_OFF, S_ADM_CSI };
#define NPAR 8
static unsigned char state;
#ifndef EMU_VT
static unsigned char row;                /* (ADM-3A: ESC = row col) */
#endif
#ifndef EMU_ADM
static unsigned char inter, par[NPAR], npar, priv;  /* (VT100: an escape sequence) */
#endif
static unsigned char top, bot = ROWS - 1;       /* the scrolling region */
static unsigned char origin, autowrap = 1, insert, newline_mode, ckm, kpam;
static unsigned char g[2], gl;                  /* G0, G1: line drawing; which one's in use */
static unsigned char sv_r, sv_c, sv_attr, sv_g0, sv_g1, sv_gl, sv_origin;
static unsigned char tabs[COLS / 8];            /* a bit per column */

/* the screen copy and the screen */

static void draw(unsigned char r, unsigned char from, unsigned char to)
{
    sh_row = r;
    sh_from = from;
    sh_to = to;
    sh_draw();
}

/* columns from..to-1 of row r blank */
static void blank(unsigned char r, unsigned char from, unsigned char to)
{
    if (from >= to)
        return;
    if (!from && to == COLS) {
        memset(chr_at(r), ' ', COLS);
        memset(atr_at(r), 0, COLS);
        scr_clrrow(r);
        return;
    }
    memset(chr_at(r) + from, ' ', to - from);
    memset(atr_at(r) + from, 0, to - from);
    draw(r, from, to);
}

/* rows t..b one down, t blank */
static void scroll_down(unsigned char t, unsigned char b)
{
    unsigned char s = srow[b], r;
    for (r = b; r > t; --r)
        srow[r] = srow[r - 1];
    srow[t] = s;
    memset(chr_at(t), ' ', COLS);
    memset(atr_at(t), 0, COLS);
    scr_top = t;
    scr_bot = b;
    scr_rscroll();
}

#ifndef EMU_ADM
/* rows t..b n rows up (or down): n rows at once, the display list rewritten once (screen.s's scr_count) */
static void scroll_rows(unsigned char t, unsigned char b, unsigned char n, unsigned char down)
{
    static unsigned char tmp[ROWS];
    unsigned char k = b - t + 1, i, j;

    if (n > k)
        n = k;
    if (!n)
        return;
    if (!scr_dlmode) {                  /* (copy scrolling: a row at a time) */
        while (n--) {
            if (down)
                scroll_down(t, b);
            else
                scroll_up(t, b);
        }
        return;
    }
    memcpy(tmp, srow + t, k);
    for (i = 0; i < k; ++i) {
        j = down ? i + k - n : i + n;
        if (j >= k)
            j -= k;
        srow[t + i] = tmp[j];
    }
    for (i = 0; i < n; ++i) {
        j = down ? t + i : b - i;
        memset(chr_at(j), ' ', COLS);
        memset(atr_at(j), 0, COLS);
    }
    scr_top = t;
    scr_bot = b;
    scr_count = n;
    if (down)
        scr_rscroll();
    else
        scr_scroll();
}
#endif

/* down a line: at the bottom of the scrolling region it scrolls */
static void ind(void)
{
    if (cur_r == bot)
        scroll_up(top, bot);
    else if (cur_r < ROWS - 1)
        ++cur_r;
}

#ifndef EMU_ADM
static void ri(void)
{
    if (cur_r == top)
        scroll_down(top, bot);
    else if (cur_r)
        --cur_r;
}
#endif

/* n characters at the cursor in (blanks) or out (the rest of the line moves) */
static void ins_chars(unsigned char n)
{
    unsigned char *p = chr_at(cur_r) + cur_c, *a = atr_at(cur_r) + cur_c, k = COLS - cur_c;
    if (n > k)
        n = k;
    memmove(p + n, p, k - n);
    memmove(a + n, a, k - n);
    memset(p, ' ', n);
    memset(a, 0, n);
    draw(cur_r, cur_c, COLS);
}

#ifndef EMU_ADM
static void del_chars(unsigned char n)
{
    unsigned char *p = chr_at(cur_r) + cur_c, *a = atr_at(cur_r) + cur_c, k = COLS - cur_c;
    if (n > k)
        n = k;
    memmove(p, p + n, k - n);
    memmove(a, a + n, k - n);
    memset(p + k - n, ' ', n);
    memset(a + k - n, 0, n);
    draw(cur_r, cur_c, COLS);
}
#endif

/* a glyph (screen.s's font) at the cursor, the slow way: after the last column, in insert mode, from UTF-8 */
static void put_glyph(unsigned char c)
{
    if (wrap_next) {
        wrap_next = 0;
        if (autowrap) {
            cur_c = 0;
            ind();
        }
    }
    if (insert)
        ins_chars(1);
    chr_at(cur_r)[cur_c] = c;
    atr_at(cur_r)[cur_c] = cur_attr;
    draw_cell(cur_r, cur_c, 0);
    if (cur_c == COLS - 1)
        wrap_next = 1;
    else
        ++cur_c;
}

/* a character, in the character set in use */
static void put(unsigned char c)
{
    if (emu_gfx && c >= 95 && c < 127)
        c = vt_gfx[c - 95];
    put_glyph(c);
}

static void erase_screen(unsigned char from_r, unsigned char to_r)
{
    unsigned char r;
    for (r = from_r; r < to_r; ++r)
        blank(r, 0, COLS);
}

/* the bell: a tone, or the screen's colours turned round, for a few frames (term.c's poll ends it) */
static void bell(void)
{
    if (opt.bell == 2)
        return;
    if (opt.bell)
        scr_color(opt.hue << 4 | opt.fglum, opt.bglum);
    else {
        AUDF1 = 0x40;                   /* ~490 Hz */
        AUDC1 = 0xa6;
    }
    bell_len = 5;
    bell_at = scr_frames | 1;
}

static void tab(void)
{
    while (cur_c < COLS - 1) {
        ++cur_c;
        if (tabs[cur_c >> 3] & (0x80 >> (cur_c & 7)))
            break;
    }
}

static void set_gfx(void)
{
    emu_gfx = g[gl];
}

static void save_cursor(void)
{
    sv_r = cur_r; sv_c = cur_c; sv_attr = cur_attr;
    sv_g0 = g[0]; sv_g1 = g[1]; sv_gl = gl; sv_origin = origin;
}

/* a terminal as it is when switched on (both emulations: what they share) */
static void vt_reset(void)
{
    top = 0;
    bot = ROWS - 1;
    origin = insert = newline_mode = ckm = kpam = 0;
    autowrap = opt.wrap;
    g[0] = g[1] = gl = 0;
    set_gfx();
    cur_attr = 0;
    cursor_off = 0;
    memset(tabs, 0x80, sizeof(tabs));   /* every 8 columns */
    save_cursor();
}

#ifndef EMU_VT
/* ---------------------------------------------------------------- ADM-3A */

static void adm_attr(unsigned char n, unsigned char on)
{
    unsigned char bit;
    switch (n) {
    case '0': bit = A_INVERSE; break;
    case '3': bit = A_UNDERLINE; break;
    case '4': cursor_off = !on; return;
    default: return;
    }
    if (on)
        cur_attr |= bit;
    else
        cur_attr &= ~bit;
}

static void adm_control(unsigned char c)
{
    wrap_next = 0;
    switch (c) {
    case 7: bell(); break;
    case 13: cur_c = 0; break;
    case 10: ind(); if (opt.lf_cr) cur_c = 0; break;
    case 8: if (cur_c) --cur_c; break;
    case 11: if (cur_r) --cur_r; break;
    case 12: if (cur_c < COLS - 1) ++cur_c; break;
    case 9: tab(); break;
    case 26: cur_r = cur_c = 0; erase_screen(0, ROWS); break;
    case 30: cur_r = cur_c = 0; break;
    case 24: blank(cur_r, cur_c, COLS); break;
    case 23: blank(cur_r, cur_c, COLS); erase_screen(cur_r + 1, ROWS); break;
    case 27: state = S_ESC; break;
    }
}

static void adm_escape(unsigned char c)
{
    state = S_GROUND;
    if (c != 'B' && c != 'C')           /* (not the attributes) */
        wrap_next = 0;
    switch (c) {
    case '=': state = S_ROW; break;
    case 'T': blank(cur_r, cur_c, COLS); break;
    case 'Y': blank(cur_r, cur_c, COLS); erase_screen(cur_r + 1, ROWS); break;
    case '*': cur_r = cur_c = 0; erase_screen(0, ROWS); break;
    case 'E': scroll_down(cur_r, ROWS - 1); break;
    case 'R': scroll_up(cur_r, ROWS - 1); break;
    case 'B': state = S_ATTR_ON; break;
    case 'C': state = S_ATTR_OFF; break;
    case '[': state = S_ADM_CSI; break;
    }
}

static void adm_byte(unsigned char c)
{
    switch (state) {
    case S_GROUND:
        if (c >= 32 && c < 127)
            put(c);
        else
            adm_control(c);
        return;
    case S_ESC:
        adm_escape(c);
        return;
    case S_ROW:
        row = c;
        state = S_COL;
        return;
    case S_COL:
        wrap_next = 0;
        row = row < 32 ? 0 : row - 32;
        c = c < 32 ? 0 : c - 32;
        cur_r = row < ROWS ? row : ROWS - 1;
        cur_c = c < COLS ? c : COLS - 1;
        break;
    case S_ATTR_ON:
    case S_ATTR_OFF:
        adm_attr(c, state == S_ATTR_ON);
        break;
    case S_ADM_CSI:                     /* parameters and intermediates until the final byte */
        if (c < 0x40 || c > 0x7e)
            return;
        break;
    }
    state = S_GROUND;
}

#endif

#ifndef EMU_ADM
/* ---------------------------------------------------------------- UTF-8 (VT100) */

/* A host with a UTF-8 locale sends UTF-8 whatever TERM says (apt's progress bar: U+2588...). A character is one cell,
   in the nearest glyph the font has: box drawing as VT100's line drawing, blocks as an inverse space or the
   checkerboard, accented Latin letters as the letter, typographic punctuation as ASCII; others ?, and ?? for those
   beyond U+FFFF (emoji, which hosts take for two columns). Below: a byte as it is, or $80 | a letter of the line
   drawing set (VT100's ESC ( 0: ` a f g j k l m n q t u v w x y z { | } ~). */
#define G(c) (0x80 | (c))
static const char box[128] =            /* U+2500-257F */
    "qqxxqqxxqqxxllllkkkkmmmmjjjjttttttttuuuuuuuuwwwwwwwwvvvvvvvvnnnnnnnnnnnnnnnnqqxxqxlllkkkmmmjjjtttuuuwwwvvvnnnlkjm???qxqxqxqxqxqx";
static const unsigned char latin1[96] = {   /* U+00A0-00FF */
    ' ', '!', 'c', G('}'), '*', 'Y', '|', 'S', '"', 'c', 'a', '<', '-', '-', 'r', '-',
    G('f'), G('g'), '2', '3', '\'', 'u', 'P', G('~'), ',', '1', 'o', '>', '?', '?', '?', '?',
    'A', 'A', 'A', 'A', 'A', 'A', 'A', 'C', 'E', 'E', 'E', 'E', 'I', 'I', 'I', 'I',
    'D', 'N', 'O', 'O', 'O', 'O', 'O', 'x', 'O', 'U', 'U', 'U', 'U', 'Y', 'P', 's',
    'a', 'a', 'a', 'a', 'a', 'a', 'a', 'c', 'e', 'e', 'e', 'e', 'i', 'i', 'i', 'i',
    'd', 'n', 'o', 'o', 'o', 'o', 'o', '/', 'o', 'u', 'u', 'u', 'u', 'y', 'p', 'y'
};
static unsigned char u_need, u_big;     /* continuation bytes to come; past U+FFFF */
static unsigned u_cp;

static void uput(unsigned cp)
{
    unsigned char c = '?', a = cur_attr;

    for (c = 0; c < lang_n; ++c)        /* the user's language's letters (lang.c): as they are */
        if (lang_cp[c] == cp) {
            put_glyph(LANG_GLYPH + c);
            return;
        }
    c = '?';
    if (cp >= 0xa0 && cp < 0x100)
        c = latin1[cp - 0xa0];
    else if (cp >= 0x2500 && cp < 0x2580)
        c = G(box[cp - 0x2500]);
    else if (cp >= 0x2588 && cp < 0x258c) {     /* full and nearly full blocks: an inverse space */
        c = ' ';
        cur_attr ^= A_INVERSE;
    } else if (cp >= 0x258c && cp < 0x2591)
        c = ' ';
    else if ((cp >= 0x2591 && cp < 0x2594) || cp == 0x2580 || cp == 0x2584)
        c = G('a');
    else if (cp >= 0x2010 && cp < 0x2016)
        c = '-';
    else if (cp >= 0x2018 && cp < 0x201c)
        c = '\'';
    else if (cp >= 0x201c && cp < 0x2020)
        c = '"';
    else
        switch (cp) {
        case 0x2022: case 0x25cf: c = G('~'); break;    /* bullets */
        case 0x2026: c = '.'; break;
        case 0x2039: case 0x2190: case 0x25c0: c = '<'; break;
        case 0x203a: case 0x2192: case 0x25b6: c = '>'; break;
        case 0x2191: case 0x25b2: c = '^'; break;
        case 0x2193: case 0x25bc: c = 'v'; break;
        case 0x20ac: c = 'E'; break;
        case 0x2122: c = 'T'; break;
        case 0x2260: c = G('|'); break;
        case 0x2264: c = G('y'); break;
        case 0x2265: c = G('z'); break;
        case 0x03c0: c = G('{'); break;
        case 0x25c6: c = G('`'); break;
        case 0x2713: case 0x2714: c = 'v'; break;
        }
    if (c & 0x80)
        c = vt_gfx[(c & 0x7f) - 95];
    put_glyph(c);
    cur_attr = a;
}

/* a byte from $80 on, in the ground state */
static void utf8(unsigned char c)
{
    if (c < 0xc0) {                     /* a continuation */
        if (!u_need) {
            put('?');
            return;
        }
        u_cp = u_cp << 6 | (c & 0x3f);
        if (--u_need)
            return;
        if (u_big) {
            put('?');
            put('?');
        } else {
            uput(u_cp);
        }
        return;
    }
    u_big = 0;
    if (c < 0xe0) {
        u_cp = c & 0x1f;
        u_need = 1;
    } else if (c < 0xf0) {
        u_cp = c & 0x0f;
        u_need = 2;
    } else {
        u_need = 3;
        u_big = 1;
    }
}

/* ---------------------------------------------------------------- VT100 */

static void reply(const char *s)
{
    tx((const unsigned char *)s, strlen(s));
}

static unsigned char p1(unsigned char i)        /* a parameter, 0 (none) taken as 1 */
{
    return i < npar && par[i] ? par[i] : 1;
}

static void home(void)
{
    cur_r = origin ? top : 0;
    cur_c = 0;
}

static void cup(unsigned char r, unsigned char c)  /* 1-based */
{
    --r;
    if (origin) {
        r += top;
        if (r > bot)
            r = bot;
    } else if (r > ROWS - 1) {
        r = ROWS - 1;
    }
    cur_r = r;
    cur_c = c > COLS ? COLS - 1 : c - 1;
}

static void restore_cursor(void)
{
    cur_r = sv_r; cur_c = sv_c; cur_attr = sv_attr;
    g[0] = sv_g0; g[1] = sv_g1; gl = sv_gl; origin = sv_origin;
    set_gfx();
}

/* SGR: underline and inverse; bold, blink and colours ignored, but for an ANSI BBS a background colour is shown
   inverse (black or the default: not) */
static void sgr(void)
{
    unsigned char i, p, n = npar ? npar : 1;
    for (i = 0; i < n; ++i) {
        p = i < npar ? par[i] : 0;
        if (charset == CS_IBM && p >= 40 && p <= 49) {
            if (p == 40 || p == 49)
                cur_attr &= ~A_INVERSE;
            else if (p < 48)
                cur_attr |= A_INVERSE;
        }
        switch (p) {
        case 0: cur_attr = 0; break;
        case 4: cur_attr |= A_UNDERLINE; break;
        case 7: cur_attr |= A_INVERSE; break;
        case 24: cur_attr &= ~A_UNDERLINE; break;
        case 27: cur_attr &= ~A_INVERSE; break;
        }
    }
}

static void mode(unsigned char on)
{
    unsigned char i;
    for (i = 0; i < npar; ++i) {
        if (priv) {
            switch (par[i]) {
            case 1: ckm = on; break;
            case 3:                     /* 80/132 columns: 80 always, but cleared as a VT100 does (vttest needs it) */
                top = 0;
                bot = ROWS - 1;
                home();
                erase_screen(0, ROWS);
                break;
            case 6: origin = on; home(); break;
            case 7: autowrap = on; break;
            case 25: cursor_off = !on; break;
            }
        } else {
            switch (par[i]) {
            case 4: insert = on; break;
            case 20: newline_mode = on; break;
            }
        }
    }
}

static void csi(unsigned char f)
{
    unsigned char n = p1(0), r;

    if (f == 'h' || f == 'l') {
        mode(f == 'h');
        return;
    }
    if (priv)
        return;
    wrap_next = 0;
    switch (f) {
    case 'A':
        r = cur_r >= top ? top : 0;
        cur_r = cur_r - r > n ? cur_r - n : r;
        break;
    case 'B':
        r = cur_r <= bot ? bot : ROWS - 1;
        cur_r = r - cur_r > n ? cur_r + n : r;
        break;
    case 'C':
        cur_c = COLS - 1 - cur_c > n ? cur_c + n : COLS - 1;
        break;
    case 'D':
        cur_c = cur_c > n ? cur_c - n : 0;
        break;
    case 'E':
        cur_c = 0;
        r = cur_r <= bot ? bot : ROWS - 1;
        cur_r = r - cur_r > n ? cur_r + n : r;
        break;
    case 'F':
        cur_c = 0;
        r = cur_r >= top ? top : 0;
        cur_r = cur_r - r > n ? cur_r - n : r;
        break;
    case 'H':
    case 'f':
        cup(n, p1(1));
        break;
    case 'd':
        cup(n, cur_c + 1);
        break;
    case 'G':
    case '`':
        cur_c = n > COLS ? COLS - 1 : n - 1;
        break;
    case 'J':
        switch (npar ? par[0] : 0) {
        case 0: blank(cur_r, cur_c, COLS); erase_screen(cur_r + 1, ROWS); break;
        case 1: erase_screen(0, cur_r); blank(cur_r, 0, cur_c + 1); break;
        case 2:
            erase_screen(0, ROWS);
            if (charset == CS_IBM)      /* (ANSI.SYS homes the cursor too: BBSes count on it) */
                home();
            break;
        }
        break;
    case 'K':
        switch (npar ? par[0] : 0) {
        case 0: blank(cur_r, cur_c, COLS); break;
        case 1: blank(cur_r, 0, cur_c + 1); break;
        case 2: blank(cur_r, 0, COLS); break;
        }
        break;
    case 'L':
    case 'M':
        if (cur_r < top || cur_r > bot)
            break;
        scroll_rows(cur_r, bot, n, f == 'L');
        cur_c = 0;
        break;
    case 'S':
    case 'T':
        scroll_rows(top, bot, n, f == 'T');
        break;
    case '@': ins_chars(n); break;
    case 'P': del_chars(n); break;
    case 'X':
        r = COLS - cur_c;
        blank(cur_r, cur_c, cur_c + (n > r ? r : n));
        break;
    case 'm': sgr(); break;
    case 'r':
        r = npar > 1 && par[1] ? par[1] : ROWS;
        if (r > ROWS)
            r = ROWS;
        if (n < r) {
            top = n - 1;
            bot = r - 1;
            home();
        }
        break;
    case 'c':
        if (!(npar && par[0]))
            reply("\x1b[?1;0c");
        break;
    case 'n':
        if (par[0] == 5) {
            reply("\x1b[0n");
        } else if (par[0] == 6) {
            strcpy(line, "\x1b[");
            strcat(utoa(cur_r - (origin ? top : 0) + 1, line + 2, 10), ";");
            strcat(utoa(cur_c + 1, line + strlen(line), 10), "R");
            reply(line);
        }
        break;
    case 'g':
        if (!(npar && par[0]))
            tabs[cur_c >> 3] &= ~(0x80 >> (cur_c & 7));
        else if (par[0] == 3)
            memset(tabs, 0, sizeof(tabs));
        break;
    case 's': save_cursor(); break;
    case 'u': restore_cursor(); break;
    }
}

static void vt_control(unsigned char c)
{
    switch (c) {
    case 7: bell(); break;
    case 8: wrap_next = 0; if (cur_c) --cur_c; break;
    case 9: wrap_next = 0; tab(); break;
    case 10:
    case 11:
    case 12:
        wrap_next = 0;
        ind();
        if (newline_mode || opt.lf_cr)
            cur_c = 0;
        break;
    case 13: wrap_next = 0; cur_c = 0; break;
    case 14: gl = 1; set_gfx(); break;
    case 15: gl = 0; set_gfx(); break;
    case 24:
    case 26: state = S_GROUND; break;
    case 27: state = S_ESC; break;
    }
}

static void vt_escape(unsigned char c)
{
    state = S_GROUND;
    switch (c) {
    case '[':
        state = S_CSI;
        npar = priv = 0;
        par[0] = 0;
        break;
    case '(':
    case ')':
        inter = c;
        state = S_CHARSET;
        break;
    case '#': state = S_HASH; break;
    case ']': state = S_OSC; break;
    case '7': save_cursor(); break;
    case '=': kpam = 1; break;          /* the keypad's application mode (a CX-85: keypad()) */
    case '>': kpam = 0; break;
    case '8': wrap_next = 0; restore_cursor(); break;
    case 'D': wrap_next = 0; ind(); break;
    case 'M': wrap_next = 0; ri(); break;
    case 'E': wrap_next = 0; cur_c = 0; ind(); break;
    case 'H': tabs[cur_c >> 3] |= 0x80 >> (cur_c & 7); break;
    case 'Z': reply("\x1b[?1;0c"); break;
    case 'c':
        vt_reset();
        cur_r = cur_c = wrap_next = 0;
        erase_screen(0, ROWS);
        break;
    default:
        if (c >= 0x20 && c <= 0x2f)     /* ESC, intermediates, a final byte (ESC % G...): dropped whole */
            state = S_ESC_INTER;
    }
}

static void vt_byte(unsigned char c)
{
    unsigned char r;

    if (c < 0x80)
        u_need = 0;                     /* (a UTF-8 sequence cut off) */
    if (c < 32 && state != S_OSC) {     /* controls act inside escape sequences too */
        vt_control(c);
        return;
    }
    switch (state) {
    case S_GROUND:
        if (c < 127)
            put(c);
        else if (c >= 0x80) {
            if (charset == CS_IBM)      /* code page 437: a glyph each (the font's upper half: lang.c) */
                put_glyph(c);
            else
                utf8(c);
        }
        break;
    case S_ESC:
        vt_escape(c);
        break;
    case S_CSI:
        if (c >= '0' && c <= '9') {
            if (!npar)
                npar = 1;
            /* (not "par[..] = r > 24 ? 255 : r * 10 + ..": cc65 2.19 -O compiles that reading r from the wrong
               place on the C stack) */
            r = par[npar - 1];
            if (r < 25)
                r = r * 10 + (c - '0');
            else
                r = 255;
            par[npar - 1] = r;
        } else if (c == ';') {
            if (!npar)
                npar = 1;
            if (npar < NPAR)
                par[npar++] = 0;
        } else if (c == '?' || c == '>') {    /* (DEC private; > secondary attributes: not answered) */
            priv = 1;
        } else if (c >= 0x40 && c <= 0x7e) {
            state = S_GROUND;
            csi(c);
        }
        /* (intermediates 0x20-0x2f and the rest: taken, the sequence goes on) */
        break;
    case S_CHARSET:
        g[inter == ')'] = c == '0';
        set_gfx();
        state = S_GROUND;
        break;
    case S_HASH:
        if (c == '8') {                 /* DECALN: the screen full of E's */
            for (r = 0; r < ROWS; ++r) {
                memset(chr_at(r), 'E', COLS);
                memset(atr_at(r), 0, COLS);
                draw(r, 0, COLS);
            }
            top = 0;
            bot = ROWS - 1;
            origin = 0;
            cur_r = cur_c = wrap_next = 0;
        }
        state = S_GROUND;
        break;
    case S_OSC:                         /* until BEL or ESC \ */
        if (c == 7)
            state = S_GROUND;
        else if (c == 27)
            state = S_OSC_ESC;
        break;
    case S_OSC_ESC:
        state = c == '\\' ? S_GROUND : S_OSC;
        break;
    case S_ESC_INTER:
        if (c >= 0x30)
            state = S_GROUND;
        break;
    }
}

#endif

/* ---------------------------------------------------------------- both */

void term_byte(unsigned char c)
{
#if defined(EMU_VT)
    vt_byte(c);
#elif defined(EMU_ADM)
    adm_byte(c);
#else
    if (emul == E_VT100)
        vt_byte(c);
    else
        adm_byte(c);
#endif
}

void term_bytes(const unsigned char *p, unsigned char n)
{
    unsigned char k;
    if (opt.strip)                      /* (what arrived: RXBUF, ours to change) */
        for (k = 0; k < n; ++k)
            ((unsigned char *)p)[k] &= 0x7f;
    while (n) {
        if (state == S_GROUND && !insert && *p >= 32 && *p < 127) {
            k = emu_text(p, n);
            if (!k) {                   /* after the last column: put() wraps */
                put(*p);
                k = 1;
            }
            p += k;
            n -= k;
        } else {
            term_byte(*p++);
            --n;
        }
    }
}

/* after OPTION+C threw away what arrived (term.c): whatever sequence was cut off ends, attributes and character
   set as normal */
void term_skipped(void)
{
    state = S_GROUND;
    wrap_next = 0;
    cur_attr = 0;
    gl = 0;
    set_gfx();
}

/* after the options dialog: another emulation (reset), or the options taken as they are now */
void term_opts(unsigned char reset)
{
    if (reset)
        term_reset();
    else
        autowrap = opt.wrap;
}

/* a new connection, or the other emulation: a terminal as it is when switched on */
void term_reset(void)
{
    state = S_GROUND;
    wrap_next = 0;
    vt_reset();
}

/* ---------------------------------------------------------------- keys */

/* the Atari key code (POKEY KBCODE, bits 0-5) of a..z */
static const unsigned char letter_kbcode[26] = {
    0x3f, 0x15, 0x12, 0x3a, 0x2a, 0x38, 0x3d, 0x39, 0x0d, 0x01, 0x05, 0x00, 0x25,
    0x23, 0x08, 0x0a, 0x2f, 0x28, 0x3e, 0x2d, 0x0b, 0x10, 0x2e, 0x16, 0x2b, 0x17
};
#define KB_9 0x30
#define KB_0 0x32
#define KB_DELETE 0x34

static unsigned char out[3];

/* an arrow: VT100 ESC [ x (ESC O x in cursor key mode), ADM-3A its control code */
static unsigned char arrow(unsigned char x, unsigned char adm)
{
    if (!VT) {
        out[0] = adm;
        return 1;
    }
    out[0] = 27;
    out[1] = ckm ? 'O' : '[';
    out[2] = x;
    return 3;
}

/* The CX-85 numeric keypad in joystick port 2, as the VT100's keypad (Altirra Hardware Reference Manual 7.7):
   a key down holds the trigger low; its code is in the stick's four bits (PORTA 4-7), and paddle B (POT3) tells
   ESCAPE (228) from 0 (1). Taken when the trigger goes down: the pots are scanned then (POTGO) and read two frames
   later. Its four left keys are VT100's PF1-PF4 (ADM-3A: ESC, DELETE, Y, N), the others digits, minus, period and
   ENTER: as typed, or ESC O x in the keypad's application mode (ESC =). There's no comma key. */
#define KP_ENTER 10
#define KP_MINUS 11
#define KP_DOT 12
#define KP_PF1 13                       /* ESCAPE NO DELETE YES: PF1-PF4 */
static const unsigned char kp_code[16] = {
    KP_PF1 + 2, 4, 5, 6, KP_PF1 + 1, 7, 8, 9, KP_PF1 + 3, 1, 2, 3, 0, KP_DOT, KP_ENTER, KP_MINUS
};
static const char kp_app[13] = "pqrstuvwxyMmn"; /* ESC O x: 0-9, ENTER, minus, period */
static const char kp_num[13] = "0123456789\r-.";
static unsigned char kp_down;
static unsigned kp_at;

void keypad(void)
{
    unsigned char k;

    if (TRIG1) {                        /* no key down */
        kp_down = 0;
        return;
    }
    if (kp_down == 1) {
        if (scr_frames - kp_at < 2)
            return;
        kp_down = 2;                    /* (held: once) */
        k = kp_code[PORTA >> 4];
        if (!k && POT3 > 100)
            k = KP_PF1;                 /* ESCAPE */
        if (k >= KP_PF1) {
            if (VT) {
                out[0] = 27;
                out[1] = 'O';
                out[2] = 'P' + k - KP_PF1;
                tx(out, 3);
            } else {
                out[0] = "\x1bN\x7fY"[k - KP_PF1];
                if (out[0] == 0x7f && opt.del_bs)
                    out[0] = 8;
                tx(out, 1);
            }
        } else if (VT && kpam) {
            out[0] = 27;
            out[1] = 'O';
            out[2] = kp_app[k];
            tx(out, 3);
        } else {
            tx((const unsigned char *)kp_num + k, 1);
        }
    } else if (!kp_down) {
        kp_down = 1;
        kp_at = scr_frames;
        POTGO = 0;
    }
}

/* what a key sends */
void key_send(unsigned char k)
{
    unsigned char kb = KBCODE, n = 1;

    if (k == ('c' | 0x80) || k == ('C' | 0x80)) {   /* OPTION+C: ^C, and what's still to come thrown away */
        out[0] = 3;
        tx(out, 1);
        skipping = 1;
        skip_at = scr_frames;
        skip_caret = 0;
        return;
    }

    /* CTRL: GEOS gives CTRL+letter as the letter, CTRL+9 and CTRL+0 as the digits; KBCODE has the key pressed last,
       bit 7 CTRL (only when it's this key's code: a key put in GEOS's queue otherwise isn't taken for CTRL) */
    if (kb & 0x80) {
        if (k >= 'a' && k <= 'z' && (kb & 0x3f) == letter_kbcode[k - 'a']) {
            out[0] = k - 'a' + 1;
            goto send;
        }
        if (k == '9' && (kb & 0x3f) == KB_9) {
            out[0] = '{';
            goto send;
        }
        if (k == '0' && (kb & 0x3f) == KB_0) {
            out[0] = '}';
            goto send;
        }
    }
#ifndef EMU_ADM
    /* SELECT+key: the user's language's letter for it (lang.c), as UTF-8. GEOS reads only OPTION of the console keys
       (the key code's bit 7, when the key goes down); SELECT is read here, when the key is taken, so it must still
       be down then (as CTRL, from KBCODE) */
    if (!(CONSOL & 2))
        for (n = 0; n < lang_n; ++n)
            if (lang_key[n] == k) {
                if (charset == CS_IBM) {        /* code page 437's letter, or the plain one (lang.c) */
                    out[0] = lang_437[n];
                    n = 1;
                    goto send;
                }
                out[0] = 0xc0 | lang_cp[n] >> 6;
                out[1] = 0x80 | (lang_cp[n] & 0x3f);
                n = 2;
                goto send;
            }
    n = 1;
#endif
    switch (k) {
    case CR:                                            /* CR, CR LF or LF (and CR LF in newline mode) */
        out[0] = opt.ret == 2 ? 10 : 13;
        if (opt.ret == 1 || newline_mode) {
            out[0] = 13;
            out[1] = 10;
            n = 2;
        }
        break;
    case TAB: out[0] = 9; break;
    case LF: out[0] = 10; break;                        /* CTRL+RETURN */
    case KEY_LARROW: out[0] = 27; break;                /* ESC */
    /* DELETE: DEL, which WordStar, RunCPM and Linux take for "delete left", or BS (the terminal menu); SHIFT+DELETE
       the other one */
    case KEY_DELETE: out[0] = opt.del_bs ? 8 : 127; break;
    case 8:                                             /* SHIFT+DELETE; CTRL+left arrow: the left arrow */
        if ((kb & 0x3f) == KB_DELETE)
            out[0] = opt.del_bs ? 127 : 8;
        else
            n = arrow('D', 8);
        break;
    case KEY_UP: n = arrow('A', 11); break;             /* (ADM-3A: ^K ^J ^L ^H) */
    case KEY_DOWN: n = arrow('B', 10); break;
    case KEY_RIGHT: n = arrow('C', 12); break;
    case KEY_F1:                                        /* CTRL+1-4: VT100's PF1-PF4, ESC O P-S */
    case KEY_F2:
    case KEY_F3:
    case KEY_F4:
        if (!VT)
            return;
        out[0] = 27;
        out[1] = 'O';
        out[2] = 'P' - KEY_F1 + k;
        n = 3;
        break;
    case KEY_F7: out[0] = '`'; break;                   /* CTRL+7, as Ice-T */
    case '[' | 0x80: out[0] = '{'; break;               /* OPTION+[ ] ' ^: the characters the keyboard lacks */
    case ']' | 0x80: out[0] = '}'; break;
    case '\'' | 0x80: out[0] = '`'; break;
    case '^' | 0x80: out[0] = '~'; break;
    default:
        if (k < 32 || k > 126)
            return;
        out[0] = k;
    }
send:
    tx(out, n);
    if (opt.echo) {                     /* shown as the host would (RETURN as a new line) */
        if (out[0] == 13 && n == 1) {
            out[1] = 10;
            n = 2;
        }
        cursor(0);
        term_bytes(out, n);
        cursor(1);
    }
}
