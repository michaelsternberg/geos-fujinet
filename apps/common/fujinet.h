/*
 * FujiNet for GEOS: FujiNet's own device and its network device N1:, classic firmware protocol
 * (fujinet-firmware include/fujiCommandID.h)
 *
 * The commands (fujinet.c; N1:'s net.c, HTTP http.c) are the same on every platform; a platform (apps/transport/<platform>) provides
 * fn_present(), fn_cmd() and in platform.h the device IDs and memory it has (FREE_RAM...).
 */

#ifndef FUJINET_H
#define FUJINET_H

#include "platform.h"     /* FN_DEV_FUJI, FN_DEV_NET, FREE_RAM, FREE_RAM_SIZE */

/* the transport: a command with an optional data frame in either direction */
#define FN_NONE         0x00
#define FN_READ         0x40
#define FN_WRITE        0x80

#define FN_OK           1
#define FN_TIMEOUT      138
#define FN_NAK          139
#define FN_DEVERR       144
#define FN_NODRIVER     255     /* GEOS here can't reach FujiNet (no FujiNet-capable disk driver) */

/* GEOS here can reach FujiNet */
unsigned char fn_present(void);
/* run a command (dir: FN_NONE, FN_READ or FN_WRITE len bytes of buf), returns its status (FN_OK...);
   fn_got is set to the bytes received */
unsigned char fn_cmd(unsigned char dev, unsigned char cmd, unsigned char dir, void *buf, unsigned len,
                     unsigned char aux1, unsigned char aux2, unsigned char timeout);
extern unsigned fn_got;

/* FujiNet ($70) */

#define FN_SSID_LEN 32
#define FN_PASS_LEN 64

typedef struct {
    char ssid[FN_SSID_LEN + 1];
    unsigned char rssi;
} fn_ssidinfo;

typedef struct {
    char ssid[FN_SSID_LEN + 1];
    char password[FN_PASS_LEN];
} fn_ssidconfig;

typedef struct {
    char ssid[33];
    char hostname[64];
    unsigned char localIP[4];
    unsigned char gateway[4];
    unsigned char netmask[4];
    unsigned char dnsIP[4];
    unsigned char macAddress[6];
    unsigned char bssid[6];
    char fn_version[15];
    /* extended ($C4) only */
    char sLocalIP[16];
    char sGateway[16];
    char sNetmask[16];
    char sDnsIP[16];
    char sMacAddress[18];
    char sBssid[18];
} fn_adapter;

#define FN_WIFI_CONNECTED       3

/* WiFi status: FN_WIFI_CONNECTED or other values, 0 on error */
unsigned char fn_wifi_status(void);
/* scan networks, returns the number found (0xff on error) */
unsigned char fn_scan(void);
unsigned char fn_scan_result(unsigned char n, fn_ssidinfo *info);
unsigned char fn_get_ssid(fn_ssidconfig *cfg);
unsigned char fn_set_ssid(fn_ssidconfig *cfg);
/* adapter config, extended ($C4) when the firmware has it: then *extended is 1 and the s... strings are filled */
unsigned char fn_adapter_config(fn_adapter *cfg, unsigned char *extended);

/* N1: network device */

#define N_READ          4
#define N_WRITE         8
#define N_READWRITE     12
#define N_EOF           136

/* open N1: on a URL ("N:HTTPS://host/path"), returns status */
unsigned char n_open(const char *url, unsigned char aux1);
/* bytes waiting, connected, error code (136 at the end) */
unsigned char n_status(unsigned *waiting, unsigned char *connected, unsigned char *err);
unsigned char n_read(void *buf, unsigned len);
unsigned char n_write(const void *buf, unsigned len);   /* (any length: in frames of 256) */
unsigned char n_close(void);

/* GET url into buf (up to max-1 bytes, 0-terminated), returns bytes read or -1 on an error (fn_error) */
int http_get(const char *url, char *buf, unsigned max);
/* or with a callback for each piece (for files too big for memory), returns 0 or -1 */
int http_stream(const char *url, char *buf, unsigned piece,
                unsigned char (*got)(char *data, unsigned len, void *ctx), void *ctx);
extern unsigned char fn_error;     /* status of the call that failed */

#endif
