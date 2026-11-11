/*
 * FujiNet for GEOS: text wrapped in a width (see ui.h; a module of its own: only the programs that wrap link it)
 */

#include <geos.h>
#include <string.h>
#include "ui.h"

unsigned char ui_wrap(const char *s, unsigned char y, unsigned x, unsigned width, unsigned char step,
                      unsigned char maxlines)
{
    static char line[81];
    unsigned char lines = 0, n, lastSpace;
    unsigned w;

    ui_use_font();
    ui_bold = 0;
    while (*s && lines < maxlines) {
        while (*s == ' ')
            ++s;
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
        if (lines + 1 == maxlines && s[n]) {
            ui_text_fit(s, y, x, width);    /* the last line: cut with "..." */
            return lines + 1;
        }
        memcpy(line, s, n);
        line[n] = 0;
        PutString(line, y, x);
        s += n;
        y += step;
        ++lines;
    }
    PutString(CPLAINTEXT, 0, 0);
    return lines;
}
