/*
 * netclean: is an N: connection 8-bit clean? (run_netclean.py builds it for a devicespec, URL, and checks.)
 *
 * It opens URL, reads whatever comes into RECV until the line has been quiet for a while (the server sends its
 * pattern first), then writes PATTERN (every byte value, the awkward sequences, every value backwards) and closes.
 * What it got, and how it went, is in memory for the runner's dump:
 *   $6000-$6FFF  the bytes received          $7F00-$7F01  how many          $7F02  $A5: done
 *   $7F03        n_open's status             $7F04        n_write's status
 */

#include <geos.h>
#include "fujinet.h"

#define RECV ((unsigned char *)0x6000)
#define RECV_MAX 0x1000
#define GOT (*(unsigned *)0x7f00)
#define DONE (*(unsigned char *)0x7f02)
#define OPEN_ST (*(unsigned char *)0x7f03)
#define WRITE_ST (*(unsigned char *)0x7f04)

static unsigned char pattern[256 + 14 + 256];
static const unsigned char awkward[14] = {
    0xff, 0xff, 0x0d, 0x00, 0x0d, 0x0a, 0x0d, 0x0d, 0x00, 0x00, 0x11, 0x13, 0x0a, 0x0d
};

void main(void)
{
    unsigned waiting, i, quiet = 0, n;
    unsigned char connected, err;

    for (i = 0; i < 256; ++i) {
        pattern[i] = i;
        pattern[256 + 14 + i] = 255 - i;
    }
    for (i = 0; i < 14; ++i)
        pattern[256 + i] = awkward[i];
    GOT = 0;
    DONE = 0;
    OPEN_ST = n_open(URL, N_READWRITE);
    if (OPEN_ST == FN_OK) {
        while (quiet < 1500) {          /* (each STATUS a few ms: several seconds of nothing) */
            if (n_status(&waiting, &connected, &err) != FN_OK)
                break;
            if (!waiting) {
                ++quiet;
                continue;
            }
            quiet = 0;
            n = waiting > 255 ? 255 : waiting;
            if (GOT + n > RECV_MAX)
                n = RECV_MAX - GOT;
            if (!n || n_read(RECV + GOT, n) != FN_OK)
                break;
            GOT += n;
        }
        WRITE_ST = n_write(pattern, 255);           /* (in pieces of up to 255, as the terminal writes) */
        if (WRITE_ST == FN_OK)
            WRITE_ST = n_write(pattern + 255, 255);
        if (WRITE_ST == FN_OK)
            WRITE_ST = n_write(pattern + 510, sizeof(pattern) - 510);
        for (i = 0; i < 1000; ++i)                   /* (time for it to go out) */
            n_status(&waiting, &connected, &err);
        n_close();
    }
    DONE = 0xa5;
    for (;;)
        ;
}
