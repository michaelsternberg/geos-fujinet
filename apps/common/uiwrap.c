/*
 * FujiNet for GEOS: text wrapped in a width (see ui.h; a module of its own: only the programs that wrap link it)
 */

#include <geos.h>
#include <string.h>
#include "ui.h"

unsigned char ui_wrap_part(const char *s, unsigned char first, unsigned char last, unsigned char y, unsigned x,
                           unsigned width, unsigned char step, unsigned char maxlines)
{
    static char line[81];
    unsigned char lines = 0, n, lastSpace, shown, bold = 0, k;
    unsigned w;

    ui_use_font();
    while (*s && lines < maxlines) {
        while (*s == ' ')
            ++s;
        ui_bold = bold;             /* the style at the line's start (codes in lines not drawn count too) */
        n = 0;
        w = 0;
        lastSpace = 0;
        while (s[n] && n < 80) {
            w += ui_char_width(s[n]);
            if (w > width)
                break;
            if (s[n] == ' ')
                lastSpace = n;
            ++n;
        }
        if (s[n] && n < 80 && lastSpace)
            n = lastSpace;         /* break at the last space that fits */
        shown = lines >= first && lines < last;
        if (lines + 1 == maxlines && s[n]) {
            if (shown)
                ui_text_fit(s, y, x, width);    /* the last line: cut with "..." */
            ++lines;
            break;
        }
        if (shown) {
            if (bold && lines == first)
                PutString(CBOLDON, 0, 0);
            memcpy(line, s, n);
            line[n] = 0;
            PutString(line, y, x);
            y += step;
        }
        for (k = 0; k < n; ++k)
            if (s[k] == BOLDON)
                bold = 1;
            else if (s[k] == PLAINTEXT)
                bold = 0;
        s += n;
        ++lines;
    }
    PutString(CPLAINTEXT, 0, 0);
    ui_bold = 0;
    return lines;
}

unsigned char ui_wrap(const char *s, unsigned char y, unsigned x, unsigned width, unsigned char step,
                      unsigned char maxlines)
{
    return ui_wrap_part(s, 0, 255, y, x, width, step, maxlines);
}
