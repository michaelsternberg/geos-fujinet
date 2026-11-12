/*
 * FujiNet Terminal, record 7: the terminal as an Atari's screen (ATASCII), 40 columns in the Atari's own font, for
 * the Atari BBSes that speak nothing else. The same functions as records 2 and 4 (term.h; the Makefile gives them a
 * prefix, its jump table is emujump.s's), so record 0 runs it as it runs them; it draws through screen.s's 40
 * columns (scr_wide) and keeps a character a cell in the screen copy, bit 7 inverse (no attributes: the ROM font
 * is where they'd be, atascii.s copies it there when a connection starts).
 *
 * What arrives is the Atari screen editor's (E:): every byte a glyph (0-31 the graphics, 96 and 123-126 the
 * diamond, spade, bar, the arrows; bit 7 inverse), except
 *   $1B ESC         the next byte a glyph even if it's one of these
 *   $1C $1D $1E $1F the cursor up, down, left, right (round to the other side)
 *   $7D             the screen cleared        $7E  back a column, a blank there      $7F  to the next tab stop
 *   $9B             EOL: the next line        $9C $9D  this line deleted, a blank one inserted
 *   $9E $9F         this column's tab stop cleared, set
 *   $FD             the bell                  $FE $FF  this character deleted, a blank one inserted
 * Writing in the last column leaves the cursor there; the next character (or an EOL) takes it to the next line.
 *
 * Keys: RETURN $9B, DELETE $7E (SHIFT+DELETE $9C), TAB $7F, the arrows (CTRL+- = + *) $1C-$1F, ESC $1B,
 * CTRL+letter the graphics characters 1-26; OPTION+I the Inverse key (what's typed with bit 7 set after it).
 */

#include <geos.h>
#include <string.h>
#include "fujinet.h"
#include "screen.h"
#include "term.h"

#define W 40
#define KBCODE (*(volatile unsigned char *)0xd209)
#define AUDF1 (*(volatile unsigned char *)0xd200)
#define AUDC1 (*(volatile unsigned char *)0xd201)
#define KB_DELETE 0x34

/* atascii.s: the OS ROM's font copied to where screen.s draws 40 columns from */
void atascii_font(void);

static unsigned char esc, inverse, tabs[W / 8];

/* ---------------------------------------------------------------- the screen */

static void down(void)
{
    if (cur_r == ROWS - 1)
        scroll_up(0, ROWS - 1);
    else
        ++cur_r;
}

static void draw(unsigned char from)
{
    sh_row = cur_r;
    sh_from = from;
    sh_to = W;
    sh_draw();
}

static void put(unsigned char c)
{
    if (wrap_next) {
        wrap_next = 0;
        cur_c = 0;
        down();
    }
    chr_at(cur_r)[cur_c] = c;
    draw_cell(cur_r, cur_c, 0);
    if (cur_c == W - 1)
        wrap_next = 1;
    else
        ++cur_c;
}

static void clear(void)
{
    unsigned char r;
    for (r = 0; r < ROWS; ++r) {
        memset(chr_at(r), ' ', W);
        scr_clrrow(r);
    }
    cur_r = cur_c = 0;
}

/* rows cur_r..23 one down, cur_r blank */
static void insert_line(void)
{
    unsigned char s = srow[ROWS - 1], r;
    for (r = ROWS - 1; r > cur_r; --r)
        srow[r] = srow[r - 1];
    srow[cur_r] = s;
    memset(chr_at(cur_r), ' ', W);
    scr_top = cur_r;
    scr_bot = ROWS - 1;
    scr_rscroll();
}

static void bell(void)
{
    if (opt.bell == 2)
        return;
    if (opt.bell)
        scr_color(opt.hue << 4 | opt.fglum, opt.bglum);
    else {
        AUDF1 = 0x40;
        AUDC1 = 0xa6;
    }
    bell_len = 5;
    bell_at = scr_frames | 1;
}

/* ---------------------------------------------------------------- what arrived */

void term_byte(unsigned char c)
{
    unsigned char *row;

    if (esc) {                          /* (ESC: the next byte a glyph, whatever it is) */
        esc = 0;
        put(c);
        return;
    }
    row = chr_at(cur_r);
    switch (c) {
    case 0x1b: esc = 1; return;
    case 0x9b: cur_c = 0; wrap_next = 0; down(); return;
    case 0x1c: cur_r = cur_r ? cur_r - 1 : ROWS - 1; break;
    case 0x1d: cur_r = cur_r < ROWS - 1 ? cur_r + 1 : 0; break;
    case 0x1e: cur_c = cur_c ? cur_c - 1 : W - 1; break;
    case 0x1f: cur_c = cur_c < W - 1 ? cur_c + 1 : 0; break;
    case 0x7d: clear(); break;
    case 0x7e:
        if (cur_c && !wrap_next)
            --cur_c;
        row[cur_c] = ' ';
        draw_cell(cur_r, cur_c, 0);
        break;
    case 0x7f:                          /* (the next stop, or the last column) */
        while (cur_c < W - 1) {
            ++cur_c;
            if (tabs[cur_c >> 3] & 0x80 >> (cur_c & 7))
                break;
        }
        break;
    case 0x9c: scroll_up(cur_r, ROWS - 1); cur_c = 0; break;
    case 0x9d: insert_line(); cur_c = 0; break;
    case 0x9e: tabs[cur_c >> 3] &= ~(0x80 >> (cur_c & 7)); return;
    case 0x9f: tabs[cur_c >> 3] |= 0x80 >> (cur_c & 7); return;
    case 0xfd: bell(); return;
    case 0xfe:
        memmove(row + cur_c, row + cur_c + 1, W - 1 - cur_c);
        row[W - 1] = ' ';
        draw(cur_c);
        break;
    case 0xff:
        memmove(row + cur_c + 1, row + cur_c, W - 1 - cur_c);
        row[cur_c] = ' ';
        draw(cur_c);
        break;
    default:
        put(c);
        return;
    }
    wrap_next = 0;                      /* (a control: the cursor where it says, no line to go on to) */
}

void term_bytes(const unsigned char *p, unsigned char n)
{
    while (n--)
        term_byte(*p++);
}

void term_skipped(void)
{
    esc = 0;
}

void term_opts(unsigned char reset)
{
    if (reset)
        term_reset();
}

/* a new connection, or this emulation chosen: the font, tab stops every 8 columns (record 0 clears the screen) */
void term_reset(void)
{
    esc = inverse = 0;
    wrap_next = 0;
    cursor_off = 0;
    cur_attr = 0;
    memset(tabs, 0x80, sizeof(tabs));
    atascii_font();
}

/* ---------------------------------------------------------------- keys */

/* the Atari key code (POKEY KBCODE, bits 0-5) of a..z */
static const unsigned char letter_kbcode[26] = {
    0x3f, 0x15, 0x12, 0x3a, 0x2a, 0x38, 0x3d, 0x39, 0x0d, 0x01, 0x05, 0x00, 0x25,
    0x23, 0x08, 0x0a, 0x2f, 0x28, 0x3e, 0x2d, 0x0b, 0x10, 0x2e, 0x16, 0x2b, 0x17
};

void keypad(void)                       /* (the CX-85: not as an Atari's) */
{
}

void key_send(unsigned char k)
{
    unsigned char kb = KBCODE, c;

    if (k == ('i' | 0x80) || k == ('I' | 0x80)) {  /* OPTION+I: the Inverse key */
        inverse ^= 0x80;
        return;
    }
    if ((kb & 0x80) && k >= 'a' && k <= 'z' && (kb & 0x3f) == letter_kbcode[k - 'a']) {
        c = (k - 'a' + 1) | inverse;    /* CTRL+letter: the graphics characters */
    } else {
        switch (k) {
        case CR: c = 0x9b; break;
        case KEY_DELETE: c = 0x7e; break;
        case 8: c = (kb & 0x3f) == KB_DELETE ? 0x9c : 0x1e; break;     /* SHIFT+DELETE, or the left arrow */
        case TAB: c = 0x7f; break;
        case KEY_UP: c = 0x1c; break;
        case KEY_DOWN: c = 0x1d; break;
        case KEY_RIGHT: c = 0x1f; break;
        case KEY_LARROW: c = 0x1b; break;                                   /* ESC */
        default:
            if (k < 32 || k > 126)
                return;
            c = k | inverse;
        }
    }
    tx(&c, 1);
    if (opt.echo) {
        cursor(0);
        term_byte(c);
        cursor(1);
    }
}
