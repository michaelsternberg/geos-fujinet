/*
 * FujiNet for GEOS: the FujiNet device's commands (N1:'s: net.c; HTTP: http.c), classic firmware (fujinet-firmware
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
