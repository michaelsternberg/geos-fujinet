/*
 * FujiNet for GEOS: N1:'s commands (a module of its own: a program that only talks to N1:, the terminal, doesn't
 * link the FujiNet device's commands or HTTP)
 */

#include <string.h>
#include "fujinet.h"

static unsigned char st4[4];            /* (the status) */

static char spec[256];

unsigned char n_open(const char *url, unsigned char aux1)
{
    unsigned l = strlen(url);
    if (l > 254)
        l = 254;
    memset(spec, 0, sizeof(spec));
    memcpy(spec, url, l);
    spec[l] = 0x9b;     /* ATASCII EOL ends the devicespec */
    /* aux2 0: no end of line translation */
    return fn_cmd(FN_DEV_NET, 'O', FN_WRITE, spec, 256, aux1, 0, 30);
}

unsigned char n_status(unsigned *waiting, unsigned char *connected, unsigned char *err)
{
    unsigned char st = fn_cmd(FN_DEV_NET, 'S', FN_READ, st4, 4, 0, 0, 10);
    *waiting = st4[0] | (unsigned)st4[1] << 8;
    *connected = st4[2];
    *err = st4[3];
    return st;
}

unsigned char n_read(void *buf, unsigned len)
{
    return fn_cmd(FN_DEV_NET, 'R', FN_READ, buf, len, len & 0xff, len >> 8, 30);
}

/* in frames of up to 256 bytes (the Atari's SIO call takes no more: a longer one went as its length's low byte,
   FujiNet filling the rest with zeros) */
unsigned char n_write(const void *buf, unsigned len)
{
    unsigned n;
    unsigned char st = FN_OK;

    while (len && st == FN_OK) {
        n = len > 256 ? 256 : len;
        st = fn_cmd(FN_DEV_NET, 'W', FN_WRITE, (void *)buf, n, n & 0xff, n >> 8, 30);
        buf = (const unsigned char *)buf + n;
        len -= n;
    }
    return st;
}

unsigned char n_close(void)
{
    return fn_cmd(FN_DEV_NET, 'C', FN_NONE, 0, 0, 0, 0, 10);
}
