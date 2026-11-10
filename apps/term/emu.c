/*
 * FujiNet Terminal, record 2: the terminal, what arrived a byte at a time. (See term.h.)
 *
 * ADM-3A (Lear Siegler), what CP/M programs and the "adm3a" terminfo entry expect, with the Kaypro and ADM-31
 * extras CP/M programs often use:
 *   CR, LF (down, scrolling at the bottom), BS / ^H left, ^K up, ^L right, TAB, ^Z clear the screen, ^^ home,
 *   ESC = row+32 col+32  the cursor to row, col
 *   ESC T, ^X  clear to the end of the line      ESC Y, ^W  clear to the end of the screen     ESC *  clear screen
 *   ESC E  insert a line                          ESC R  delete a line
 *   ESC B n / ESC C n  attribute n on / off: 0 inverse, 3 underline, 4 the cursor (B4 shows it, C4 hides it);
 *                      1 (half bright) and 2 (blinking) are taken and ignored
 * Writing in the last column leaves the cursor there; the next character written goes to the start of the next line
 * (scrolling at the bottom), and any control character or cursor move first cancels that. So both work: programs
 * installed for an ADM-3A with its AUTO NEW LINE switch off (WordStar: it writes a mark in the bottom right corner,
 * which mustn't scroll) and the "adm3a" terminfo entry's auto margin ("am"). Unknown ESC sequences are dropped, and so are VT100/ANSI ones (ESC [ ... final
 * letter): hosts send some whatever TERM says (bash's ESC [ ? 2004 h). VT100 comes next.
 */

#include <geos.h>
#include <string.h>
#include "fujinet.h"
#include "screen.h"
#include "term.h"

enum { S_GROUND, S_ESC, S_ROW, S_COL, S_ATTR_ON, S_ATTR_OFF, S_CSI };
static unsigned char state, row;

static void newline(void)
{
    if (cur_r == ROWS - 1)
        scroll_up(0, ROWS - 1);
    else
        ++cur_r;
}

static void put(unsigned char c)
{
    if (wrap_next) {
        wrap_next = 0;
        cur_c = 0;
        newline();
    }
    chr_at(cur_r)[cur_c] = c;
    atr_at(cur_r)[cur_c] = cur_attr;
    draw_cell(cur_r, cur_c, 0);
    if (cur_c == COLS - 1)
        wrap_next = 1;
    else
        ++cur_c;
}

/* rows top..bot one down, top blank */
static void scroll_down(unsigned char top, unsigned char bot)
{
    unsigned char s = srow[bot], r;
    for (r = bot; r > top; --r)
        srow[r] = srow[r - 1];
    srow[top] = s;
    memset(chr_at(top), ' ', COLS);
    memset(atr_at(top), 0, COLS);
    scr_top = top;
    scr_bot = bot;
    scr_rscroll();
}

/* the cursor's row from its column on blank */
static void clear_eol(void)
{
    unsigned char c;
    for (c = cur_c; c < COLS; ++c) {
        chr_at(cur_r)[c] = ' ';
        atr_at(cur_r)[c] = 0;
        draw_cell(cur_r, c, 0);
    }
}

/* and the rows below it */
static void clear_eos(void)
{
    unsigned char r;
    clear_eol();
    for (r = cur_r + 1; r < ROWS; ++r) {
        memset(chr_at(r), ' ', COLS);
        memset(atr_at(r), 0, COLS);
        scr_clrrow(r);
    }
}

static void clear_screen(void)
{
    cur_r = cur_c = 0;
    clear_eos();
}

static void attr(unsigned char n, unsigned char on)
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

static void control(unsigned char c)
{
    wrap_next = 0;
    switch (c) {
    case 13:
        cur_c = 0;
        break;
    case 10:
        newline();
        break;
    case 8:
        if (cur_c)
            --cur_c;
        break;
    case 11:
        if (cur_r)
            --cur_r;
        break;
    case 12:
        if (cur_c < COLS - 1)
            ++cur_c;
        break;
    case 9:
        cur_c = (cur_c | 7) + 1;
        if (cur_c > COLS - 1)
            cur_c = COLS - 1;
        break;
    case 26:
        clear_screen();
        break;
    case 30:
        cur_r = cur_c = 0;
        break;
    case 24:
        clear_eol();
        break;
    case 23:
        clear_eos();
        break;
    case 27:
        state = S_ESC;
        break;
    }
}

static void escape(unsigned char c)
{
    state = S_GROUND;
    if (c != 'B' && c != 'C')           /* (not the attributes) */
        wrap_next = 0;
    switch (c) {
    case '=': state = S_ROW; break;
    case 'T': clear_eol(); break;
    case 'Y': clear_eos(); break;
    case '*': clear_screen(); break;
    case 'E': scroll_down(cur_r, ROWS - 1); break;
    case 'R': scroll_up(cur_r, ROWS - 1); break;
    case 'B': state = S_ATTR_ON; break;
    case 'C': state = S_ATTR_OFF; break;
    case '[': state = S_CSI; break;
    }
}

void term_byte(unsigned char c)
{
    switch (state) {
    case S_GROUND:
        if (c >= 32 && c < 127)
            put(c);
        else
            control(c);
        return;
    case S_ESC:
        escape(c);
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
        attr(c, state == S_ATTR_ON);
        break;
    case S_CSI:                         /* parameters and intermediates until the final byte */
        if (c < 0x40 || c > 0x7e)
            return;
        break;
    }
    state = S_GROUND;
}

/* a new connection: a terminal as it is when switched on */
void term_reset(void)
{
    state = S_GROUND;
    wrap_next = 0;
    cur_attr = 0;
    cursor_off = 0;
}
