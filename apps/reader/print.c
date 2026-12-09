/*
 * FujiNet Reader, record 4 (reader.h): the post being read printed, its page or all of it (the file menu), as
 * text or with its pictures (a dialog asks)
 *
 * In text: GEOS's printer driver (the one the deskTop chose, PRNT_NAME) loaded at $7900, its StartASCII and
 * PrintASCII (the printer's own letters, 10 a inch), a page of paper PAPER_LINES lines. The post's pages asked for
 * again as the printer wants them: COLS wide (code broken there), no pictures, in ASCII:
 *   GET <server>/v1/reader/post?id=<id>&key=<key>&page=<n>&max=2000&cols=72&<query>
 * With its pictures (the dialog's YES): the server draws the sheets (server/geosnet/printout.py), the driver's
 * size of one (GetDimensions), and sends them a card row at a time (PackBits-packed), for its StartPrint and
 * PrintBuffer:
 *   GET <server>/v1/reader/printout?id=<id>&key=<key>&page=<n, 0: all>&max=2000&pics=1&cols=<the screen's>&w=80&h=94&<query>
 * The driver is over BUF's end and the language's font (the system font meanwhile): afterwards the font is read again, and the posts' list
 * (dropped) and the post's page fetched again.
 */

#include <geos.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "fujinet.h"
#include "ui.h"
#include "font.h"
#include "prefs.h"
#include "reader.h"

#define PRN 0x7900                  /* GEOS's printer drivers: their jump table */
#define PRNT_NAME ((char *)0x8465)    /* the printer driver chosen: its name (GEOS's PrntFilename) */
#define PRN_INIT (PRN + 0)
#define PRN_START (PRN + 3)         /* a page of graphics; X: error */
#define PRN_BUFFER (PRN + 6)        /* r0: a card row, r1: 1920 bytes for the driver; X: error */
#define PRN_STOP (PRN + 9)          /* the page's end: form feed */
#define PRN_DIMS (PRN + 12)         /* X: cards across, Y: card rows down */
#define PRN_ASCII (PRN + 15)        /* r0: a text */
#define PRN_START_ASCII (PRN + 18)  /* X: error */
#define COLS 72                     /* a line's characters, after MARGIN spaces: 76 of an 8" line's 80 */
#define MARGIN "    "
#define PAPER_LINES 60              /* of a page's 66 (6 a inch) */
#define GET_MAX (0x7900 - 0x6400 - 1)   /* the answer: BUF up to the driver */
#define WORK BUF                    /* the driver's r1 (1920 bytes) */
#define PIECE (BUF + 2048)          /* the printout as it comes, 256 bytes at a time */
#define MAX_CARDS 80

static unsigned char lineNo, err, stop, k, hang;   /* hang: a list item's lines after its first, indented */
static unsigned char at, last, of; /* the post's page printed, the last to print, the post's pages */
static unsigned printed;            /* lines, for the status line */

static unsigned char stopped(void);
static char out[COLS + 8], tmp[COLS + 1];

/* a card row of the printout (below $6000: the driver takes a row from $6000-$7FFF for the background screen's) */
#pragma bss-name (push, "OVERLAY4")
static unsigned char cardRow[MAX_CARDS * 8];
#pragma bss-name (pop)
static unsigned char cards, rows, rowNo, sheet, sheets, head, headN, lit, run;
static unsigned rowAt, rowBytes;

static const dlgBoxStr askPictures = {
    DB_DEFPOS(1),
    DB_TXTSTR(TXT_LN_X, TXT_LN_1_Y, CBOLDON "Print the pictures too?"),
    DB_TXTSTR(TXT_LN_X, TXT_LN_2_Y, CPLAINTEXT "Then it's all printed as graphics:"),
    DB_TXTSTR(TXT_LN_X, TXT_LN_3_Y, "slower, with the accents."),
    DB_ICON(YES, DBI_X_0, DBI_Y_2),
    DB_ICON(CANCEL, DBI_X_1, DBI_Y_2),
    DB_ICON(NO, DBI_X_2, DBI_Y_2),
    DB_END
};

/* the kernal's and the driver's routines called here, not through cc65's library (its code would be record 0's) */
#define call(a) __asm__("jsr %w", a)
#define GETNEXTCHAR 0xc2a7
#define GETFILE 0xc208

static unsigned char startPage(void)
{
    call(PRN_START_ASCII);
    __asm__("stx %v", err);
    lineNo = 0;
    return err;
}

/* the status line, from the left (ui_status centres it: a count that changes would move it about) */
static void status(const char *s)
{
    SetPattern(0);
    ui_rect(win.bot - 11, win.bot - 1, win.left + 1, win.right - 1);
    Rectangle();
    ui_use_font();
    PutString((char *)s, win.bot - 3, win.left + 8);
}

/* a line of text (COLS at most) printed, a new page after PAPER_LINES; the status line says so, a line at a
   time, and ESC stops it */
static void line(const char *s)
{
    if (err || stopped())
        return;
    if (lineNo >= PAPER_LINES) {
        call(PRN_STOP);
        if (startPage())
            return;
    }
    sprintf(out, hang ? MARGIN "  %s\r" : MARGIN "%s\r", s);
    r0 = (unsigned)out;
    call(PRN_ASCII);
    ++lineNo;
    sprintf(row, "ESC: stop.   Printing page %u of %u, line %u", at, of, ++printed);
    status(row);
}

/* a line of c under the line printed last (out: the margin, its text, CR) */
static void rule(char c)
{
    unsigned char n = strlen(out) - 5;
    memset(tmp, c, n);
    tmp[n] = 0;
    line(tmp);
}

/* a paragraph, word-wrapped to COLS (a list item's, "- ...", its lines after the first under its text) */
static void para(char *s)
{
    char *b, c;
    unsigned char w = COLS;
    hang = 0;
    while (strlen(s) > w) {
        for (b = s + w; b > s && *b != ' '; --b)
            ;
        if (b == s)
            b = s + w;
        c = *b;
        *b = 0;
        line(s);
        *b = c;
        s = b;
        if (*s == ' ')
            ++s;
        if (out[4] == '-' && out[5] == ' ') {
            hang = 1;
            w = COLS - 2;
        }
    }
    line(s);
    hang = 0;
}

/* ESC pressed: the printing stopped (after the line printed) */
static unsigned char stopped(void)
{
    for (;;) {
        call(GETNEXTCHAR);
        __asm__("sta %v", k);
        if (!k)
            break;
        if (UI_KEY_BACK(k))
            stop = 1;
    }
    return stop;
}

/* page n of the post printed; returns its post's pages (0: it couldn't be had) */
static unsigned char printPage(unsigned char n)
{
    static char *f[5];
    char *p, *nl, *t;
    unsigned char pages = 0, ch = prefs_charset;
    int got;

    prefs_charset = 0;              /* (the printer's letters: ASCII) */
    sprintf(url, "%s/v1/reader/post?id=%s&key=%s&page=%u&max=%u&cols=%u&%s", prefs.server, feedId, postKey, n,
            PAGE_MAX, COLS, query());
    prefs_charset = ch;
    got = http_get(url, BUF, GET_MAX);
    if (got < 0) {
        ui_net_error("Can't get the post's page.", prefs.server);
        return 0;
    }
    for (p = BUF; *p && !err; p = nl) {
        nl = strchr(p, '\n');
        if (nl)
            *nl++ = 0;
        else
            nl = p + strlen(p);
        t = p + 2;
        if (!strncmp(p, "POST|", 5) && split(p, f, 5) == 5) {
            of = pages = atoi(f[2]);
            if (printWhat == PRINT_POST)
                last = pages;
            if (n == 1 || printWhat == PRINT_PAGE) {      /* the title on the first page printed */
                para(f[3]);
                rule('=');
                if (n > 1)
                    sprintf(tmp, "%.40s, page %u of %u", feedName, n, pages);
                else
                    sprintf(tmp, "%.40s, %.20s", feedName, f[4]);
                line(tmp);
                line("");
            }
        } else if (!strncmp(p, "ERR|", 4)) {
            ui_message("The server says:", p + 4);
            return 0;
        } else if (p[1] != '|')
            ;
        else if (p[0] == 'C')
            line(t);
        else if (p[0] == 'H') {
            line("");
            para(t);
            rule('-');
        } else if (p[0] == 'T') {
            para(t);
            line("");
        }
    }
    return pages;
}

/* the card row filled: printed (a sheet started first, ended after its last row); 0: stop */
static unsigned char printRow(void)
{
    rowAt = 0;
    if (stopped())
        return 0;
    if (!rowNo) {
        call(PRN_START);
        __asm__("stx %v", err);
        if (err)
            return 0;
    }
    r0 = (unsigned)cardRow;
    r1 = (unsigned)WORK;
    call(PRN_BUFFER);
    __asm__("stx %v", err);
    if (err)
        return 0;
    sprintf(row, "ESC: stop.   Printing page %u of %u, row %u of %u", sheet + 1, sheets, rowNo + 1, rows);
    status(row);
    if (++rowNo == rows) {
        call(PRN_STOP);
        rowNo = 0;
        ++sheet;
    }
    return 1;
}

/* the printout's bytes as they come: its first line (PRINT|<sheets>, or what went wrong, in tmp), then the rows
   (PackBits: n < 128, n+1 bytes as they are; n > 128, the next byte 257-n times); 0: stop */
static unsigned char got(char *d, unsigned len, void *ctx)
{
    unsigned char b;
    (void)ctx;
    while (len--) {
        b = *d++;
        if (head) {
            if (b != '\n') {
                if (headN < COLS)
                    tmp[headN++] = b;
                continue;
            }
            tmp[headN] = head = 0;
            if (strncmp(tmp, "PRINT|", 6))
                return 0;
            sheets = atoi(tmp + 6);
            if (!sheets)
                return 0;
            continue;
        }
        if (run) {                  /* the byte repeated */
            if (run > rowBytes - rowAt)
                run = rowBytes - rowAt;
            memset(cardRow + rowAt, b, run);
            rowAt += run;
            run = 0;
        } else if (lit) {
            cardRow[rowAt++] = b;
            --lit;
        } else if (b < 128)
            lit = b + 1;
        else if (b > 128)
            run = 257 - b;
        if (rowAt >= rowBytes && !printRow())
            return 0;
    }
    return 1;
}

/* the post (or its page) printed with its pictures, as the server drew it */
static void printPictures(void)
{
    unsigned char ch = prefs_charset;
    call(PRN_DIMS);
    __asm__("stx %v", cards);
    __asm__("sty %v", rows);
    if (cards > MAX_CARDS)
        cards = MAX_CARDS;
    rowBytes = cards * 8;
    head = 1;
    headN = lit = run = rowNo = sheet = sheets = 0;
    rowAt = 0;
    tmp[0] = 0;
    status("Drawing the pages (the server)...");
    prefs_charset = 0;
    sprintf(url, "%s/v1/reader/printout?id=%s&key=%s&page=%u&max=%u&pics=1&cols=%u&w=%u&h=%u&%s", prefs.server,
            feedId, postKey, printWhat == PRINT_PAGE ? page : 0, PAGE_MAX, codeCols, cards, rows, query());
    prefs_charset = ch;
    if (http_stream(url, PIECE, 256, got, NULL) < 0 && !stop && !err) {
        if (head || !sheets)
            ui_net_error("Can't get the printout.", prefs.server);
        else
            ui_message("The printout stopped:", "the server's answer broke off.");
    } else if (!sheets && tmp[0] && !stop)
        ui_message("The server says:", tmp);
    if (rowNo)                      /* a sheet stopped part way: out */
        call(PRN_STOP);
}

void print_run(void)
{
    unsigned char n, last, pages, pics;
    want = SCR_POST;                /* (the post again afterwards, where it was) */
    if (!postKey[0])
        return;
    if (!PRNT_NAME[0]) {
        ui_message("There's no printer chosen.", "(Choose one on the deskTop.)");
        return;
    }
    n = DoDlgBox(&askPictures);
    if (n != YES && n != NO)
        return;
    pics = n == YES;
    /* the driver is loaded over the language's font ($7C00): text in the system font until it's read again (drawn
       with a font that's no longer there, GEOS ran off into memory) */
    ui_font(NULL);
    status("Getting the printer driver...");
    r6 = (unsigned)PRNT_NAME;       /* GetFile: the driver to its own address */
    r0L = r10L = 0;
    r2 = r3 = r7 = 0;
    call(GETFILE);
    __asm__("stx %v", err);
    n = err;
    dropped = 1;                    /* BUF's: the posts' list (and the font) printed over */
    if (n) {
        ui_message("Couldn't load the printer driver:", PRNT_NAME);
        goto done;
    }
    call(PRN_INIT);
    err = stop = 0;
    if (pics) {
        printPictures();
        goto end;
    }
    if (startPage()) {
        ui_message("The printer doesn't answer.", PRNT_NAME);
        goto done;
    }
    at = last = of = printWhat == PRINT_PAGE ? page : 1;
    printed = 0;
    do {
        sprintf(row, "Getting page %u of %u...", at, of);
        status(row);
        pages = printPage(at);
        if (!pages)
            break;
        if (printWhat == PRINT_POST)
            last = pages;
    } while (!err && !stopped() && ++at <= last);
    if (lineNo)
        call(PRN_STOP);
end:
    if (err)
        ui_message("The printer stopped:", "it doesn't answer.");
done:
    font_lang(feedLang);
    strcpy(itemKey[storyN], postKey);   /* (the post page: this post again, where it was; the list fetched again) */
}
