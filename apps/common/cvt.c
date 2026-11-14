/*
 * FujiNet for GEOS: a convert (.cvt) file written to the disk as it comes (cvt.h)
 *
 * A convert file: the directory entry (30 bytes, then "PRG formatted GEOS file V1.0" or "SEQ ..."), 254 bytes; the
 * header block's 254; a VLIR file's record block (a record's blocks and its last block's last byte + 1, (0,$ff) or
 * (0,0) a record without data); then the data, a VLIR record's in whole 254-byte blocks (the last record's last
 * block may be cut after the bytes that count).
 */

#include <geos.h>
#include <string.h>
#include "cvt.h"

/* common/disk.s */
unsigned char __fastcall__ disk_alloc(struct tr_se *ts);
unsigned char disk_free_slot(void);
extern struct tr_se disk_slot_ts;

static void writeBlk(void)
{
    if (!cvt.err)
        cvt.err = PutBlock(&cvt.cur, (char *)cvt.blk);
}

static void alloc(struct tr_se *ts)
{
    *ts = cvt.cur;
    if (!cvt.err) {
        cvt.err = disk_alloc(ts);
        ++cvt.nblocks;
    }
}

static void chainStart(void)
{
    cvt.have = 0;
    cvt.full = 0;
}

static void chainByte(unsigned char b)
{
    if (cvt.full) {     /* the block is full and there's more: on to a new one */
        alloc(&cvt.next);
        cvt.blk[0] = cvt.next.track;
        cvt.blk[1] = cvt.next.sector;
        writeBlk();
        cvt.cur = cvt.next;
        cvt.used = 0;
        cvt.full = 0;
    }
    if (!cvt.have) {
        alloc(&cvt.cur);
        cvt.first = cvt.cur;
        cvt.have = 1;
        cvt.used = 0;
    }
    cvt.blk[2 + cvt.used++] = b;
    if (cvt.used == 254)
        cvt.full = 1;
}

/* the chain's last block: (0, index of its last byte), lastByte 0: as many as there are */
static void chainEnd(unsigned char lastByte)
{
    if (!cvt.have) {
        /* no data: one empty block */
        alloc(&cvt.cur);
        cvt.first = cvt.cur;
        cvt.used = 0;
    }
    cvt.blk[0] = 0;
    cvt.blk[1] = lastByte ? lastByte : cvt.used + 1;
    writeBlk();
}

static void nextRecord(void)
{
    /* records without data keep their entry (0,0 or 0,$ff) */
    while (cvt.rec < 127 && cvt.recs[2 * cvt.rec] == 0) {
        cvt.idx[2 * cvt.rec] = 0;
        cvt.idx[2 * cvt.rec + 1] = cvt.recs[2 * cvt.rec + 1];
        ++cvt.rec;
    }
    if (cvt.rec >= 127) {
        cvt.phase = 4;
        return;
    }
    cvt.recLen = cvt.recs[2 * cvt.rec] * 254u;
    cvt.recValid = cvt.recLen - 254u + cvt.recs[2 * cvt.rec + 1] - 1u;
    cvt.pos = 0;
    chainStart();
}

void cvt_begin(void)
{
    memset(&cvt, 0, sizeof(cvt));
}

unsigned char cvt_bytes(const unsigned char *d, unsigned len)
{
    unsigned i;
    unsigned char b;

    for (i = 0; i < len && !cvt.err; ++i) {
        b = d[i];
        switch (cvt.phase) {
        case 0:
            cvt.entry[cvt.pos++] = b;
            if (cvt.pos == 254) {
                if (memcmp(cvt.entry + 33, " formatted GEOS file", 20)) {
                    cvt.err = CVT_NOT;
                    return 0;
                }
                cvt.vlir = cvt.entry[21] == 1;
                cvt.phase = 1;
                cvt.pos = 0;
            }
            break;
        case 1:
            cvt.header[cvt.pos++] = b;
            if (cvt.pos == 254) {
                cvt.pos = 0;
                cvt.phase = cvt.vlir ? 2 : 3;
                chainStart();
            }
            break;
        case 2:
            cvt.recs[cvt.pos++] = b;
            if (cvt.pos == 254) {
                cvt.rec = 0;
                cvt.phase = 3;
                nextRecord();
            }
            break;
        case 3:
            if (!cvt.vlir) {
                chainByte(b);
                break;
            }
            if (cvt.pos < cvt.recValid)
                chainByte(b);
            if (++cvt.pos == cvt.recLen) {
                chainEnd(cvt.recs[2 * cvt.rec + 1]);
                cvt.idx[2 * cvt.rec] = cvt.first.track;
                cvt.idx[2 * cvt.rec + 1] = cvt.first.sector;
                ++cvt.rec;
                nextRecord();
            }
            break;
        }
    }
    return !cvt.err;
}

unsigned cvt_short(void)
{
    return cvt.vlir && cvt.phase == 3 && cvt.pos < cvt.recValid ? cvt.recValid - cvt.pos : 0;
}

unsigned char cvt_finish(void)
{
    unsigned char off;
    struct tr_se hdrTs, dataTs;

    if (cvt.phase < 3)
        return CVT_NOT;
    if (!cvt.vlir) {
        chainEnd(0);
    } else if (cvt.phase == 3) {
        /* a convert file may end with its last record's last block cut after the bytes that count */
        if (cvt.pos < cvt.recValid)
            return CVT_NOT;     /* cut short */
        chainEnd(cvt.recs[2 * cvt.rec + 1]);
        cvt.idx[2 * cvt.rec] = cvt.first.track;
        cvt.idx[2 * cvt.rec + 1] = cvt.first.sector;
        ++cvt.rec;
        nextRecord();
        if (cvt.phase != 4)
            return CVT_NOT;     /* records missing */
    }
    dataTs = cvt.first;
    /* header block */
    alloc(&hdrTs);
    cvt.blk[0] = 0;
    cvt.blk[1] = 0xff;
    memcpy(cvt.blk + 2, cvt.header, 254);
    cvt.cur = hdrTs;
    writeBlk();
    if (cvt.vlir) {
        while (cvt.rec < 127) {        /* records not in the file */
            cvt.idx[2 * cvt.rec] = 0;
            cvt.idx[2 * cvt.rec + 1] = 0;
            ++cvt.rec;
        }
        alloc(&dataTs);
        cvt.blk[0] = 0;
        cvt.blk[1] = 0xff;
        memcpy(cvt.blk + 2, cvt.idx, 254);
        cvt.cur = dataTs;
        writeBlk();
    }
    if (cvt.err)
        return cvt.err;
    /* directory entry: the convert file's, with this disk's blocks */
    cvt.entry[1] = dataTs.track;
    cvt.entry[2] = dataTs.sector;
    cvt.entry[19] = hdrTs.track;
    cvt.entry[20] = hdrTs.sector;
    cvt.entry[28] = cvt.nblocks & 0xff;
    cvt.entry[29] = cvt.nblocks >> 8;
    off = disk_free_slot();
    if (!off)
        return FULL_DIRECTORY;
    memcpy((char *)0x8000 + off, cvt.entry, 30);    /* diskBlkBuf */
    cvt.err = PutBlock(&disk_slot_ts, (char *)0x8000);
    if (cvt.err)
        return cvt.err;
    return PutDirHead();
}
