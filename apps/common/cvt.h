/*
 * FujiNet for GEOS: a convert (.cvt) file written to the disk as a GEOS file as its bytes come (common/cvt.c): the
 * GEOS Store's downloads, CVT Install's files on the disk
 *
 *   cvt_begin(); cvt_bytes(..) for each piece, in order; cvt_finish()
 *
 * The blocks are allocated (SetNextFree, in curDirHead) and written as they come, the header (and a VLIR file's
 * record block), the directory entry and PutDirHead last: a failure before then is undone with GetDirHead.
 */

#ifndef CVT_H
#define CVT_H

#include <geos.h>
#include "platform.h"

struct cvt_state {
    unsigned char phase;        /* 0 directory entry, 1 header, 2 VLIR record block, 3 data, 4 done */
    unsigned pos;               /* bytes into this part */
    unsigned char entry[254], header[254], recs[254], idx[254];
    unsigned char vlir;
    unsigned char rec;          /* VLIR: the record arriving */
    unsigned recLen, recValid;  /* its bytes in the file and the ones that count */
    unsigned nblocks;
    unsigned char err;          /* a GEOS error, or CVT_NOT */
    /* the chain being written */
    unsigned char blk[256];
    unsigned char used;         /* bytes in blk after the link */
    unsigned char have, full;
    struct tr_se cur, first, next;
};

/* in free memory, $7800-$7D0C (the GEOS Store keeps its list before it and more after) */
#define CVT_RAM (FREE_RAM + 0x1800)
#define cvt (*(struct cvt_state *)CVT_RAM)

/* not a convert file, or one cut short */
#define CVT_NOT 0xfe

void cvt_begin(void);
/* the next len bytes of the file: 0 when it has failed (cvt.err) */
unsigned char cvt_bytes(const unsigned char *d, unsigned len);
/* the bytes a VLIR file's record still needs (its last block cut after them), 0 if none or not VLIR */
unsigned cvt_short(void);
/* all of it came: the file finished on the disk, 0 or the error (CVT_NOT, FULL_DIRECTORY, a disk error) */
unsigned char cvt_finish(void);

#endif
