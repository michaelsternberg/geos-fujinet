/* prntest: loads the printer driver ("FujiNet Epson") and prints a page of graphics, then a page of text.
   The graphics: a frame around the page, a diagonal, a text copied from GEOS's screen (system font) and
   columns of dots that are $9B (Atari's EOL, which the Atari's printer driver sends as $9A); then two rows drawn
   into GEOS's background screen, passed as geoWrite does. */

#include <geos.h>
#include <string.h>

enum { INIT, START, BUFFER, STOP, DIMS, ASCII, START_ASCII, NLQ };
unsigned char __fastcall__ prn_call(unsigned char entry);
void __fastcall__ prn_r0(const void *p);

#define SCREEN ((unsigned char *)0xa038)      /* GEOS's screen on the Atari: 40 bytes a line */
static unsigned char row[640];
static unsigned char err[8];
static char msg[40];

/* the test runner stops the emulator here (a breakpoint on _done) */
void done(void)
{
    for (;;)
        ;
}

static void note(const char *s, unsigned char y)
{
    PutString((char *)s, y, 10);
}

static void card_row(unsigned char r, unsigned char rows)
{
    unsigned char c, l, y;
    memset(row, 0, sizeof row);
    for (c = 0; c < 80; ++c)
        for (l = 0; l < 8; ++l) {
            y = r * 8 + l;
            /* the text: screen lines 40-71, cards 2-41, rows 2-5 */
            if (r >= 2 && r < 6 && c >= 2 && c < 42)
                row[c * 8 + l] = SCREEN[(unsigned)(40 + y - 16) * 40 + c - 2];
            /* the diagonal: x = 2y from the top left */
            if ((unsigned)y * 2 / 8 == c)
                row[c * 8 + l] |= 0x80 >> ((y * 2) & 7);
        }
    for (l = 0; l < 8; ++l) {
        row[l] |= 0x80;                 /* left edge */
        row[79 * 8 + l] |= 0x01;        /* right edge */
    }
    if (r == 0)
        for (c = 0; c < 80; ++c)
            row[c * 8] = 0xff;          /* top edge */
    if (r == rows - 1)
        for (c = 0; c < 80; ++c)
            row[c * 8 + 7] = 0xff;      /* bottom edge */
    if (r == 8)                         /* cards 60-61: every column $9B (pins 1, 4, 5, 7, 8) */
        for (c = 60; c < 62; ++c)
            for (l = 0; l < 8; ++l)
                row[c * 8 + l] = (0x9b >> (7 - l)) & 1 ? 0xff : 0;
}

void main(void)
{
    unsigned char r, rows;
    UseSystemFont();
    note("prntest: the FujiNet Epson printer driver", 10);
    PutString("ABCDEFGHIJKLMNOPQRSTUVWXYZ abcdefghijklmnopqrstuvwxyz", 48, 4);
    PutString("0123456789 The quick brown fox jumps over the lazy dog.", 60, 4);
    err[0] = GetFile(0, "FujiNet Epson", 0, 0, 0);
    if (err[0]) {
        note("no printer driver", 100);
        done();
    }
    prn_call(INIT);
    rows = 12;
    prn_r0((void *)0x7680);             /* as geoWrite: r0 is its print buffer for StartPrint too */
    err[1] = prn_call(START);
    for (r = 0; r < rows; ++r) {
        card_row(r, rows);
        prn_r0(row);
        err[2] |= prn_call(BUFFER);
    }
    /* as geoWrite prints: draw into the background screen (lines 144-151 the left half of the page, 152-159
       the right), pass its address in the C64's layout ($7680: card rows 18 and 19) */
    dispBufferOn = ST_WR_BACK;
    for (r = 0; r < 2; ++r) {
        /* not cleared here: the driver clears it at StartPrint and after each row, as geoWrite expects */
        PutString(r ? "2nd row from the background screen: left" : "Background screen (geoWrite's way): left",
                  151, 4);
        PutString(r ? "and right half, 2nd row" : "and the right half of the page", 159, 4);
        prn_r0((void *)0x7680);
        err[2] |= prn_call(BUFFER);
    }
    dispBufferOn = ST_WR_FORE;
    err[3] = prn_call(STOP);
    err[4] = prn_call(DIMS);
    err[5] = prn_call(START_ASCII);
    prn_r0("Draft: Hello from GEOS on the Atari, through FujiNet.\r");
    prn_call(ASCII);
    prn_r0("A second line, then NLQ:\r");
    prn_call(ASCII);
    prn_call(NLQ);
    prn_r0("NLQ: The quick brown fox jumps over the lazy dog.\r");
    prn_call(ASCII);
    err[6] = prn_call(STOP);
    msg[0] = 0;
    for (r = 0; r < 7; ++r) {
        char s[4];
        s[0] = '0' + (err[r] >> 4);
        s[1] = "0123456789ABCDEF"[err[r] & 15];
        s[2] = ' ';
        s[3] = 0;
        if (s[0] > '9') s[0] += 7;
        strcat(msg, s);
    }
    note(msg, 110);
    note("prntest done", 120);
    done();
}
