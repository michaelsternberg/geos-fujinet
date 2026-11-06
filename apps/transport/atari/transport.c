/*
 * FujiNet for GEOS on the Atari: commands over SIO, through the disk driver's SIO entry (geos-atari's
 * drv/sio-call.inc in the FujiNet-capable SIO drivers): the same polled POKEY code as the disk, at its speed
 */

#include <string.h>
#include "fujinet.h"
#include "sio.h"

unsigned fn_got;
unsigned char fn_error;

static fn_dcb dcb;

unsigned char fn_cmd(unsigned char dev, unsigned char cmd, unsigned char dir, void *buf, unsigned len,
                     unsigned char aux1, unsigned char aux2, unsigned char timeout)
{
    unsigned char st;

    if (!fn_present())
        return fn_error = FN_NODRIVER;
    dcb.dev = dev;
    dcb.unit = 1;
    dcb.cmd = cmd;
    dcb.stat = dir;
    dcb.buf = buf;
    dcb.timeout = timeout;
    dcb.len = len;
    dcb.aux1 = aux1;
    dcb.aux2 = aux2;
    st = fn_sio(&dcb);
    fn_got = dir == FN_NONE ? 0 : dcb.len;
    if (st != FN_OK)
        fn_error = st;
    return st;
}

