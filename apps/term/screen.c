/* FujiNet Terminal: the screen's C part (screen.s has the rest) */
#include <string.h>
#include "screen.h"

#define SCREEN 0xa038u

static unsigned char tmp[320];

/* GEOS's display list again, the rows put back in screen order first (scrolling with the terminal's own display
   list leaves them anywhere): row r's memory swapped with the memory at row r's place */
void scr_close(void)
{
    unsigned char r, s;
    unsigned want, at;

    if (!scr_dlmode)
        return;
    for (r = 0; r < 24; ++r) {
        want = SCREEN + r * 320u;
        at = scr_rowlo[r] | (unsigned)scr_rowhi[r] << 8;
        if (at == want)
            continue;
        for (s = r + 1; s < 24; ++s)
            if ((scr_rowlo[s] | (unsigned)scr_rowhi[s] << 8) == want)
                break;
        memcpy(tmp, (void *)want, 320);
        memcpy((void *)want, (void *)at, 320);
        memcpy((void *)at, tmp, 320);
        scr_rowlo[s] = at & 0xff;
        scr_rowhi[s] = at >> 8;
        scr_rowlo[r] = want & 0xff;
        scr_rowhi[r] = want >> 8;
    }
    scr_geosdl();
}
