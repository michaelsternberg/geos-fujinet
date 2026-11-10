/*
 * FujiNet Terminal, record 2: the terminal, what arrived a byte at a time. A plain terminal so far: ADM-3A and VT100
 * come next. (See term.h.)
 */

#include <geos.h>
#include "fujinet.h"
#include "term.h"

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

void term_byte(unsigned char c)
{
    switch (c) {
    case 13:
        cur_c = 0;
        wrap_next = 0;
        break;
    case 10:
    case 11:
    case 12:
        newline();
        break;
    case 8:
        if (cur_c)
            --cur_c;
        wrap_next = 0;
        break;
    case 9:
        cur_c = (cur_c | 7) + 1;
        if (cur_c > COLS - 1)
            cur_c = COLS - 1;
        break;
    default:
        if (c >= 32 && c < 127)
            put(c);
    }
}
