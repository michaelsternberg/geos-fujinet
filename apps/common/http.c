/*
 * FujiNet for GEOS: an HTTP(S) GET over N1:, in pieces (http_stream) or whole (http_get)
 */

#include <string.h>
#include "fujinet.h"

int http_stream(const char *url, char *buf, unsigned piece,
                unsigned char (*got)(char *data, unsigned len, void *ctx), void *ctx)
{
    unsigned waiting, n, idle = 0;
    unsigned char connected, err;

    if (piece > 256)
        piece = 256;
    if (n_open(url, N_READ) != FN_OK)
        return -1;
    for (;;) {
        if (n_status(&waiting, &connected, &err) != FN_OK) {
            n_close();
            return -1;
        }
        if (waiting == 0) {
            /* an error first: a connection that failed (207, the server not there) isn't connected either */
            if (err > 1 && err != N_EOF) {
                fn_error = err;
                n_close();
                return -1;
            }
            if (!connected || err == N_EOF)
                break;
            if (++idle > 2000) {        /* nothing for a long time */
                fn_error = FN_TIMEOUT;
                n_close();
                return -1;
            }
            continue;
        }
        idle = 0;
        n = waiting < piece ? waiting : piece;
        if (n_read(buf, n) != FN_OK) {
            n_close();
            return -1;
        }
        if (!got(buf, n, ctx)) {
            n_close();
            return -1;
        }
    }
    n_close();
    return 0;
}

struct getctx {
    char *buf;
    unsigned len, max;
};

static char piecebuf[256];

static unsigned char collect(char *data, unsigned len, void *ctx)
{
    struct getctx *c = ctx;
    if (c->len + len >= c->max)
        len = c->max - 1 - c->len;
    memcpy(c->buf + c->len, data, len);
    c->len += len;
    return 1;
}

int http_get(const char *url, char *buf, unsigned max)
{
    struct getctx c;
    c.buf = buf;
    c.len = 0;
    c.max = max;
    if (http_stream(url, piecebuf, sizeof(piecebuf), collect, &c) < 0)
        return -1;
    buf[c.len] = 0;
    return (int)c.len;
}
