/*
 * FujiNet for GEOS on the Atari: the disk driver's SIO entry ("SIOC" at $904E, JSR $9053, geos-atari
 * drv/sio-call.inc), a device control block like the Atari OS's
 */

#ifndef SIO_H
#define SIO_H

typedef struct {
    unsigned char dev;      /* device ID */
    unsigned char unit;     /* 1 */
    unsigned char cmd;
    unsigned char stat;     /* in: FN_READ/FN_WRITE/FN_NONE, out: status (FN_OK...) */
    void *buf;
    unsigned char timeout;  /* seconds */
    unsigned char res;
    unsigned len;           /* 1-256, after a read: bytes received */
    unsigned char aux1, aux2;
} fn_dcb;

/* run a command, returns its status (sio.s) */
unsigned char __fastcall__ fn_sio(fn_dcb *dcb);

#endif
