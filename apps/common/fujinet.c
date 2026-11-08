/*
 * FujiNet for GEOS: the FujiNet device's and N1:'s commands, classic firmware (fujinet-firmware
 * include/fujiCommandID.h), on any platform: fn_cmd() is the platform's (apps/transport/<platform>)
 */

#include <string.h>
#include "fujinet.h"

/* FujiNet device */

#define FUJI_GET_SSID                   0xFE
#define FUJI_SCAN_NETWORKS              0xFD
#define FUJI_GET_SCAN_RESULT            0xFC
#define FUJI_SET_SSID                   0xFB
#define FUJI_GET_WIFISTATUS             0xFA
#define FUJI_GET_ADAPTERCONFIG          0xE8
#define FUJI_GET_ADAPTERCONFIG_EXTENDED 0xC4

static unsigned char small[4];

unsigned char fn_wifi_status(void)
{
    if (fn_cmd(FN_DEV_FUJI, FUJI_GET_WIFISTATUS, FN_READ, small, 1, 0, 0, 5) != FN_OK)
        return 0;
    return small[0];
}

unsigned char fn_scan(void)
{
    /* the count is 1 byte in today's firmware, 4 in older Atari versions: a short frame is accepted */
    if (fn_cmd(FN_DEV_FUJI, FUJI_SCAN_NETWORKS, FN_READ, small, 4, 0, 0, 20) != FN_OK)
        return 0xff;
    return small[0];
}

unsigned char fn_scan_result(unsigned char n, fn_ssidinfo *info)
{
    memset(info, 0, sizeof(*info));
    return fn_cmd(FN_DEV_FUJI, FUJI_GET_SCAN_RESULT, FN_READ, info, sizeof(*info), n, 0, 5);
}

unsigned char fn_get_ssid(fn_ssidconfig *cfg)
{
    memset(cfg, 0, sizeof(*cfg));
    return fn_cmd(FN_DEV_FUJI, FUJI_GET_SSID, FN_READ, cfg, sizeof(*cfg), 0, 0, 5);
}

unsigned char fn_set_ssid(fn_ssidconfig *cfg)
{
    return fn_cmd(FN_DEV_FUJI, FUJI_SET_SSID, FN_WRITE, cfg, sizeof(*cfg), 1, 0, 20);
}

unsigned char fn_adapter_config(fn_adapter *cfg, unsigned char *extended)
{
    unsigned char st;

    memset(cfg, 0, sizeof(*cfg));
    st = fn_cmd(FN_DEV_FUJI, FUJI_GET_ADAPTERCONFIG_EXTENDED, FN_READ, cfg, sizeof(*cfg), 0, 0, 5);
    *extended = st == FN_OK;
    if (st == FN_OK)
        return st;
    /* firmware without the extended config: the binary fields only */
    memset(cfg, 0, sizeof(*cfg));
    return fn_cmd(FN_DEV_FUJI, FUJI_GET_ADAPTERCONFIG, FN_READ, cfg, 140, 0, 0, 5);
}

/* N1: */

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
    unsigned char st = fn_cmd(FN_DEV_NET, 'S', FN_READ, small, 4, 0, 0, 10);
    *waiting = small[0] | (unsigned)small[1] << 8;
    *connected = small[2];
    *err = small[3];
    return st;
}

unsigned char n_read(void *buf, unsigned len)
{
    return fn_cmd(FN_DEV_NET, 'R', FN_READ, buf, len, len & 0xff, len >> 8, 30);
}

unsigned char n_write(const void *buf, unsigned len)
{
    return fn_cmd(FN_DEV_NET, 'W', FN_WRITE, (void *)buf, len, len & 0xff, len >> 8, 30);
}

unsigned char n_close(void)
{
    return fn_cmd(FN_DEV_NET, 'C', FN_NONE, 0, 0, 0, 0, 10);
}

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
