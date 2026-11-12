/*
 * FujiNet Terminal, record 6: a file received or sent by XMODEM (terminal -> receive file, send file). It's in place
 * of the terminal's record meanwhile (nothing is shown as a terminal); record 0 asks for it (do_action, PA_RECV,
 * PA_SEND), after record 8 (xask.c) has asked for the file and the drive: xm_name, xm_drive, and for sending
 * xm_first, here (the program's zeroed data, there between records). The transfer is on that drive; the
 * program's is current again afterwards.
 *
 * XMODEM (Ward Christensen's, with the CRC and 1K additions): the receiver starts it, C asking for CRC-16 (three
 * times, three seconds apart), then NAK for the arithmetic checksum (senders without CRC). A block is SOH (128
 * bytes) or STX (1024), its number and the number's complement, the data, the CRC (high byte first) or checksum. A
 * good one is written and ACKed, the one before again (our ACK lost) ACKed and dropped, a bad one NAKed once the
 * line is quiet; EOT ends it (ACKed). Ten bad blocks in a row, a block out of order, ESC, or the sender's CAN CAN:
 * cancelled (CAN CAN CAN), and the blocks given back (GetDirHead: nothing is on the disk until the end).
 *
 * The file is written as it comes, on the program's drive, as the GEOS Store writes a program: a chain of blocks
 * allocated one at a time (common/disk.s), its header (a GEOS data file: "FujiTerm File", its icon), the directory
 * entry, PutDirHead last. A block's data is held until the next one comes, so that the last can lose its padding:
 * XMODEM sends whole blocks, the end filled with ^Z ($1A), which is taken off (a file that really ends in $1A loses
 * it too: XMODEM can't tell).
 *
 * Sending: the receiver starts it (C or NAK, up to a minute: the BBS's upload begun first, or after). A file's data
 * as it is on the disk, a sequential file's chain (a VLIR file, a GEOS program or document, is turned down: what
 * would the other end do with its records?). 1K blocks (STX) to a receiver that asked for CRC, 128 (SOH) for the
 * end of the file and to one that asked for checksums; a 1K block NAKed three times is sent again as 128s (a
 * receiver without 1K). The last block padded with ^Z. Each block until it's ACKed (NAK or ten seconds: again),
 * then EOT until that's ACKed.
 */

#include <geos.h>
#include <string.h>
#include <stdlib.h>
#include "fujinet.h"
#include "screen.h"
#include "term.h"
#include "datafile.h"
#include "download_icon.h"              /* (build/icons: icons/download.txt) */

/* common/disk.s */
unsigned char __fastcall__ disk_alloc(struct tr_se *ts);
unsigned char disk_free_slot(void);
extern struct tr_se disk_slot_ts;

#define SOH 0x01
#define STX 0x02
#define EOT 0x04
#define ACK 0x06
#define NAK 0x15
#define CAN 0x18
#define SUB 0x1a
#define SECOND 50                       /* frames (PAL; an NTSC second is 60: a little shorter) */
#define MAX_ERRORS 10
#define TIMEOUT (-1)
#define CLASS "FujiTerm File V1.0"

/* in the record (the screen copy's memory is the terminal's): a block as it comes, the one before it, the GEOS
   block being filled */
#pragma data-name (push, "OVERLAY6")
static unsigned char pkt[3 + 1024 + 2] = { 0 };     /* number, its complement, data, CRC or checksum (sending:
                                                       SOH or STX before them) */
static unsigned char held[1024] = { 0 };
static unsigned char blk[256] = { 0 };
/* the last bytes that came (a ring: the block it failed on among them), saved as "XMODEM LOG" when it fails:
   what a sender did, to be looked at on a PC */
#define CAP_MAX 512
static unsigned char cap[CAP_MAX] = { 0 };
#pragma data-name (pop)

char xm_name[17];
unsigned char xm_sending, xm_drive;
struct tr_se xm_first;
#define fname xm_name
#define sending xm_sending
static const char *note;
static unsigned char rxpos, rxlen, err, used, have, esc, gone;
unsigned char xm_crc;                   /* CRC-16, not the checksum (xfer.s's too) */
#define crc xm_crc

/* xfer.s: the CRC-16 (XMODEM's: CCITT polynomial, from 0) or the arithmetic checksum of len bytes */
unsigned __fastcall__ xm_check(const unsigned char *p, unsigned len);
#define check xm_check
static unsigned held_len, nblocks, nrecv, caplen, capat;
static unsigned total;                  /* the bytes written, and how many times that went past 64K (no long */
static unsigned char total64;           /* numbers: cc65's routines for them would be in record 0) */
static struct tr_se cur, first, next;

/* ---------------------------------------------------------------- the line */

/* The next byte from N:, TIMEOUT after about frames frames (or ESC, or the connection gone). The time is counted
   in waits for the next frame between STATUS commands while nothing has come, not from scr_frames: the SIO driver
   has interrupts off during a transfer, and asked back to back FujiNet's transfers would swallow nearly every
   frame's interrupt, so that the count hardly moved (a frame can still be lost to one: a timeout runs long, never
   short). */
static int get(unsigned frames)
{
    unsigned waiting, t;
    unsigned char connected, e, n;

    while (rxpos == rxlen) {
        if (GetNextChar() == KEY_LARROW) {
            esc = 1;
            return TIMEOUT;
        }
        if (n_status(&waiting, &connected, &e) != FN_OK)
            return TIMEOUT;
        if (!waiting) {
            if (!connected) {
                gone = 1;
                return TIMEOUT;
            }
            if (!frames--)
                return TIMEOUT;
            for (t = scr_frames; t == scr_frames; )      /* (the next frame) */
                ;
            continue;
        }
        n = waiting > RXMAX ? RXMAX : waiting;
        if (n_read(RXBUF, n) != FN_OK)
            return TIMEOUT;
        rxpos = 0;
        rxlen = n;
    }
    cap[capat] = RXBUF[rxpos];
    capat = (capat + 1) & (CAP_MAX - 1);
    if (caplen < CAP_MAX)
        ++caplen;
    return RXBUF[rxpos++];
}

static void send(unsigned char b)
{
    n_write(&b, 1);
}

/* what's still coming thrown away, until the line's been quiet for a second */
static void purge(void)
{
    while (get(SECOND) != TIMEOUT)
        ;
}

static void cancel(void)
{
    static const unsigned char cans[3] = { CAN, CAN, CAN };
    n_write(cans, 3);
    purge();
}

/* ---------------------------------------------------------------- the file */

static void put_blk(void)
{
    if (!err)
        err = PutBlock(&cur, (char *)blk);
}

static void alloc(struct tr_se *ts)
{
    *ts = cur;
    if (!err) {
        err = disk_alloc(ts);
        ++nblocks;
    }
}

/* a byte into the chain (a full block written, linked to the next) */
static void out(unsigned char b)
{
    if (used == 254) {
        alloc(&next);
        blk[0] = next.track;
        blk[1] = next.sector;
        put_blk();
        cur = next;
        used = 0;
    }
    if (!have) {
        alloc(&cur);
        first = cur;
        have = 1;
        used = 0;
    }
    blk[2 + used++] = b;
}

static void flush_held(void)
{
    unsigned i;
    for (i = 0; i < held_len; ++i)
        out(held[i]);
    if (total + held_len < total)
        ++total64;
    total += held_len;
    held_len = 0;
}

/* the chain ended, its header, the directory entry, the BAM: 0 saved, or a GEOS error */
static unsigned char finish(void)
{
    struct fileheader *h = (struct fileheader *)blk;
    struct tr_se hdr;
    unsigned char off, *e, i;

    while (held_len && held[held_len - 1] == SUB)  /* (the last block's padding) */
        --held_len;
    flush_held();
    if (!have) {                        /* (nothing: one empty block) */
        alloc(&cur);
        first = cur;
        used = 0;
    }
    blk[0] = 0;
    blk[1] = used + 1;
    put_blk();
    alloc(&hdr);                        /* the header block: a GEOS data file */
    memset(blk, 0, sizeof(blk));
    h->n_block.track = 0;
    h->n_block.sector = 0xff;
    h->icon_desc[0] = 0x83;
    h->icon_desc[1] = 21;
    h->icon_desc[2] = 63 | 0x80;
    memcpy(h->icon_pic, download_icon, sizeof(h->icon_pic));
    h->dostype = 0x83;
    h->type = DATA;
    h->structure = SEQUENTIAL;
    strcpy(h->class_name, CLASS);
    strcpy(h->note, "Received by XMODEM with the FujiNet Terminal.");
    cur = hdr;
    put_blk();
    if (err)
        return err;
    off = disk_free_slot();
    if (!off)
        return FULL_DIRECTORY;
    e = (unsigned char *)0x8000 + off;  /* (diskBlkBuf: the directory block with the free entry) */
    memset(e, 0, 30);
    e[0] = 0x83;                        /* (USR, closed) */
    e[1] = first.track;
    e[2] = first.sector;
    off = strlen(fname);
    for (i = 0; i < 16; ++i)
        e[3 + i] = i < off ? fname[i] : 0xa0;     /* (the name padded with $A0) */
    e[19] = hdr.track;
    e[20] = hdr.sector;
    e[21] = SEQUENTIAL;
    e[22] = DATA;
    memcpy(e + 23, &system_date, 5);    /* (year, month, day, hour, minute) */
    e[28] = nblocks & 0xff;
    e[29] = nblocks >> 8;
    err = PutBlock(&disk_slot_ts, (char *)0x8000);
    return err ? err : PutDirHead();
}

/* ---------------------------------------------------------------- the protocol */

/* the size so far at the end of line: bytes, or K past 64K */
static void size(void)
{
    static char num[6];
    if (total64) {
        strcat(line, utoa(total64 * 64 + total / 1024, num, 10));
        strcat(line, "K");
    } else {
        strcat(line, utoa(total, num, 10));
        strcat(line, " bytes");
    }
}

static void progress(const char *what)
{
    static char num[6];
    strcpy(line, " XMODEM: ");
    strcat(line, what);
    strcat(line, utoa(nrecv, num, 10));
    strcat(line, crc ? " blocks (CRC), " : " blocks (checksum), ");
    size();
    strcat(line, "    ESC cancels");
    status_text(line);
}

/* a block's number, complement, data and check after its SOH or STX: 1 if it's all there and right */
static unsigned char block(unsigned len)
{
    unsigned i, sum, n = 2 + len + 1 + crc;
    int c;

    for (i = 0; i < n; ++i) {
        if ((c = get(SECOND)) == TIMEOUT) {
            /* One byte short in CRC mode: a sender that took our C for a NAK and sends checksums (old ones do,
               rather than ignore it). The checksum tells: if it's right, checksums from now on. */
            if (!crc || i != n - 1 || esc || gone)
                return 0;
            crc = 0;
            break;
        }
        pkt[i] = c;
    }
    if (pkt[0] != (unsigned char)~pkt[1])
        return 0;
    sum = check(pkt + 2, len);
    if (!crc)
        return sum == pkt[2 + len];
    return pkt[2 + len] == sum >> 8 && pkt[3 + len] == (sum & 0xff);
}

static unsigned char failed(const char *why)
{
    GetDirHead();                       /* (the blocks given back) */
    if (caplen && !esc) {               /* what came, for a look on a PC (the header made in RXBUF: done with) */
        if (caplen == CAP_MAX) {        /* (the ring turned round: in order, the oldest first; pkt as room) */
            memcpy(pkt, cap + capat, CAP_MAX - capat);
            memcpy(pkt + CAP_MAX - capat, cap, capat);
            memcpy(cap, pkt, CAP_MAX);
        }
        save_data("XMODEM LOG", "FujiTerm Log V1.0", download_icon, cap, caplen, (struct fileheader *)RXBUF);
    }
    strcpy(line, why);
    note = sending ? "" : "Nothing was saved.";
    return 0;
}

/* the start, either way: the counts */
static void start(void)
{
    rxpos = rxlen = 0;
    caplen = capat = 0;
    err = used = have = esc = gone = 0;
    held_len = nblocks = nrecv = 0;
    total = 0;
    total64 = 0;
    cur.track = cur.sector = 0;
    note = "";
}

static unsigned char xm_receive(void)
{
    unsigned char expect = 1, errors = 0, tries = 0;
    unsigned len;
    int c;

    start();
    GetDirHead();
    /* the start: C for CRC three times, then NAK for the checksum, until a block comes */
    for (;;) {
        crc = tries < 3;
        if (++tries > 6)
            return failed("The sender didn't start.");
        send(crc ? 'C' : NAK);
        progress("waiting for the sender... ");
        do
            c = get(3 * SECOND);
        while (c != TIMEOUT && c != SOH && c != STX && c != CAN && c != EOT);
        if (esc || gone)
            break;
        if (c != TIMEOUT)
            break;
    }
    for (;;) {
        if (esc) {
            cancel();
            return failed("Cancelled.");
        }
        if (gone)
            return failed("The connection closed.");
        if (c == EOT) {
            send(ACK);
            if ((err = finish()) != 0) {
                GetDirHead();
                strcpy(line, err == FULL_DIRECTORY ? "The directory is full." : "The disk had an error.");
                note = "Nothing was saved.";
                return 0;
            }
            strcpy(line, "Saved: ");
            strcat(line, fname);
            strcat(line, ", ");
            size();
            strcat(line, ".");
            return 1;
        }
        if (c == CAN && get(SECOND) == CAN)
            return failed("The sender cancelled it.");
        if ((c == SOH || c == STX) && block(len = c == SOH ? 128 : 1024)) {
            if (pkt[0] == expect) {     /* the next block: the one before written, this one held */
                flush_held();
                if (err) {
                    cancel();
                    return failed(err == INSUFF_SPACE ? "The disk is full." : "The disk had an error.");
                }
                memcpy(held, pkt + 2, len);
                held_len = len;
                ++expect;
                ++nrecv;
                errors = 0;
                send(ACK);
                progress("");
            } else if (pkt[0] == (unsigned char)(expect - 1)) {
                send(ACK);              /* (again: our ACK was lost) */
            } else {
                cancel();
                return failed("The blocks came out of order.");
            }
        } else {                        /* garbage, a bad block, or nothing */
            if (++errors == MAX_ERRORS) {
                cancel();
                return failed("Too many errors.");
            }
            purge();
            send(nrecv || !crc ? NAK : 'C');
            progress("again... ");
        }
        c = get(10 * SECOND);
    }
}

/* ---------------------------------------------------------------- sending */

static unsigned char k1, num;
static unsigned len, n;                 /* the block's size, the file's bytes in it */

/* held filled from the file, up to 1024 bytes (cur: the next block of its chain, used: bytes taken from blk,
   have: its bytes) */
static void fill(void)
{
    unsigned char m;
    while (held_len < 1024 && !err) {
        if (used == have) {
            if (!cur.track)
                return;
            if ((err = GetBlock(&cur, (char *)blk)) != 0)
                return;
            cur.track = blk[0];
            cur.sector = blk[1];
            have = blk[0] ? 254 : blk[1] > 1 ? blk[1] - 1 : 0;     /* (the last: its link the last byte's place) */
            used = 0;
            continue;
        }
        m = have - used;
        if (m > 1024 - held_len)
            m = 1024 - held_len;
        memcpy(held + held_len, blk + 2 + used, m);
        used += m;
        held_len += m;
    }
}

/* the next block in pkt from what's held (1K if there's more than 7 128s' worth), padded with ^Z */
static void make(void)
{
    unsigned c;
    fill();
    len = k1 && held_len > 7 * 128 ? 1024 : 128;
    n = held_len < len ? held_len : len;
    pkt[0] = len == 1024 ? STX : SOH;
    pkt[1] = num;
    pkt[2] = ~num;
    memcpy(pkt + 3, held, n);
    memset(pkt + 3 + n, SUB, len - n);
    c = check(pkt + 3, len);
    pkt[3 + len] = crc ? c >> 8 : c;
    pkt[4 + len] = c;
}

/* the receiver's answer: ACK, NAK (its C for the first), CAN, or TIMEOUT; anything else ignored */
static int answer(unsigned frames)
{
    int c;
    do
        c = get(frames);
    while (c != TIMEOUT && c != ACK && c != NAK && c != CAN && !(c == 'C' && num == 1));
    if (c == CAN && get(SECOND) != CAN)
        c = NAK;
    return c;
}

static unsigned char xm_send(void)
{
    unsigned char errors, tries = 60;
    int c, d;

    start();
    cur = xm_first;
    num = 0;
    progress("waiting for the receiver... ");
    /* C (CRC) or NAK (checksum), up to a minute's quiet. The receiver's comes alone: nothing after it for half a
       second but more of them (sent while it waited, taken here, not later for NAKs; the last says which). A C in
       what the BBS says ("Ctrl-C", "Ctrl-X to abort") has text after it: the blocks went to its menu as commands. */
    for (;;) {
        c = get(SECOND);
        if (c == TIMEOUT && !esc && !gone && --tries)
            continue;
        if (esc || gone || c == TIMEOUT || c == CAN)
            goto stop;
        while (c == 'C' || c == NAK) {
            if ((d = get(SECOND / 2)) == TIMEOUT)
                goto started;
            if (d != 'C' && d != NAK)
                break;
            c = d;
        }
    }
started:
    if (esc || gone)
        goto stop;
    k1 = crc = c == 'C';
    for (num = 1;; ++num) {
        make();
        if (err) {
            cancel();
            return failed("The disk had an error.");
        }
        if (!n)
            break;
        for (errors = 0;;) {
            n_write(pkt, 3 + len + 1 + crc);
            progress(errors ? "again... " : "");
            if ((c = answer(10 * SECOND)) == ACK)
                break;
            if (esc || gone || c == CAN)
                goto stop;
            if (++errors == MAX_ERRORS) {
                cancel();
                return failed("Too many errors.");
            }
            if (errors == 3 && len == 1024) {   /* (no 1K at the other end) */
                k1 = 0;
                make();
            }
        }
        memmove(held, held + n, held_len -= n);
        if (total + n < total)
            ++total64;
        total += n;
        ++nrecv;
    }
    for (tries = 0; tries < 10; ++tries) {  /* EOT, until it's ACKed (some NAK the first) */
        send(EOT);
        if ((c = answer(5 * SECOND)) == ACK) {
            strcpy(line, "Sent: ");
            strcat(line, fname);
            strcat(line, ", ");
            size();
            strcat(line, ".");
            return 1;
        }
        if (esc || gone || c == CAN)
            break;
    }
stop:
    if (esc) {
        cancel();
        return failed("Cancelled.");
    }
    if (gone)
        return failed("The connection closed.");
    if (c == CAN)
        return failed("The receiver cancelled it.");
    return failed(num == 0 ? "The receiver didn't start." : "The receiver didn't answer.");
}

/* the transfer xm_ask asked for: what came of it in line, and a second line for its message in xm_note */
static void drive(unsigned char d)
{
    if (curDrive != d) {
        SetDevice(d);
        OpenDisk();
    }
}

const char *xm_go(void)
{
    unsigned char home = curDrive;
    drive(xm_drive);
    if (sending)
        xm_send();
    else
        xm_receive();
    drive(home);
    return note;
}
