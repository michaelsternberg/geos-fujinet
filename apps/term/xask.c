/*
 * FujiNet Terminal, record 8: what an XMODEM transfer (record 6) is to do, asked before record 6 is loaded. Sending:
 * the file, chosen from a list of the drive's sequential files, with a Send button.
 * Receiving: the name it's saved as. Either way the drive, shown under the list or the name: Disk is the other
 * drive (with one drive: the disk read again, another may have been put in). The program's drive is current
 * again afterwards (its records are read from it); record 6 goes to xm_drive for the transfer.
 *
 * The list is read from the directory here, in its order: every sequential file, GEOS's of any type and plain
 * (non-GEOS) ones, up to MAX_FILES (DESK TOP's limit). GEOS's own file list (DBGETFILES) showed 15, of one type.
 * A program or document (VLIR) can't be sent as it is: not listed. The list is the phone book's (common/uilist.c),
 * a copy built into this record with its names changed (x_list_...: the Makefile).
 */

#include <geos.h>
#include <string.h>
#include "fujinet.h"
#include "term.h"

#define DE ((unsigned char *)0x8400)    /* dirEntryBuf: FindFile's */
#define DIR_HEAD ((unsigned char *)0x8200)      /* curDirHead: the directory's first block at 0, 1 */
#define MAX_FILES 144
#define DISK_NAME ((unsigned char *)0x8290)     /* curDirHead's disk name (16 characters, $A0 after it) */
#define R5 0x0c                         /* (r5: the dialog's name buffer, for DB_GETSTR) */

/* the send dialog: the list at the left, the buttons at its right, the drive under it */
#define S_TOP 28
#define S_BOT 159
#define S_LEFT 44
#define S_RIGHT 275
#define L_TOP (S_TOP + 20)              /* the list (9 rows) */
#define L_BOT (S_TOP + 109)
#define L_LEFT (S_LEFT + 8)
#define L_RIGHT (S_LEFT + 167)
/* the receive dialog */
#define R_TOP 36
#define R_BOT 151
#define R_LEFT 40
#define R_RIGHT 279

static unsigned char sending;
static void drawDrive(void);
static void sendPress(void);
static void sendDraw(void);
static void listClick(void);

/* the files' names, and a directory block, in the record's memory but not in its file */
#pragma bss-name (push, "OVBSS8")
static char names[MAX_FILES][17];
static unsigned char dirBlk[256];
#pragma bss-name (pop)
static ui_list list;

#pragma data-name (push, "OVERLAY8")
static char disk[26] = { 0 };          /* "Drive A: " and the disk's name */
static struct window area = { L_TOP, L_BOT, L_LEFT, L_RIGHT };
/* the Send button, drawn as GEOS's own (6 cards by 16 lines; two runs of 48 bytes as they are) */
static const unsigned char sendPic[] = {
    0xb0, 0xff, 0xff, 0xff, 0xff, 0xff, 0xfe, 0x80, 0x00, 0x00, 0x00, 0x00, 0x03, 0x80, 0x00, 0x00, 0x00, 0x00, 0x03,
    0x80, 0x0f, 0x00, 0x00, 0x0c, 0x03, 0x80, 0x19, 0x80, 0x00, 0x0c, 0x03, 0x80, 0x18, 0x1e, 0x7c, 0x7c, 0x03, 0x80,
    0x18, 0x33, 0x66, 0xcc, 0x03, 0x80, 0x0f, 0x33, 0x66, 0xcc, 0x03, 0xb0, 0x80, 0x01, 0xbf, 0x66, 0xcc, 0x03, 0x80,
    0x01, 0xb0, 0x66, 0xcc, 0x03, 0x80, 0x19, 0xb3, 0x66, 0xcc, 0x03, 0x80, 0x0f, 0x1e, 0x66, 0x7c, 0x03, 0x80, 0x00,
    0x00, 0x00, 0x00, 0x03, 0x80, 0x00, 0x00, 0x00, 0x00, 0x03, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x7f, 0xff, 0xff,
    0xff, 0xff, 0xff
};
static struct icondef sendIcon = { (char *)sendPic, 0, 0, 6, 16, (unsigned)sendPress };
#pragma data-name (pop)

static const dlgBoxStr sendDialog = {
    DB_SETPOS(1, S_TOP, S_BOT, S_LEFT, S_RIGHT),
    DB_TXTSTR(8, 12, "Send which file by XMODEM?"),
    DB_USRICON(22, 20, &sendIcon),
    DB_ICON(DISK, 22, 44),
    DB_ICON(CANCEL, 22, 93),
    DB_USRROUT(sendDraw),
    DB_OPVEC(listClick),
    DB_END
};

/* (the field first: it takes r5, which drawing text can change) */

static const dlgBoxStr recvDialog = {
    DB_SETPOS(1, R_TOP, R_BOT, R_LEFT, R_RIGHT),
    DB_GETSTR(16, 30, R5, 16),
    DB_TXTSTR(16, 14, "Receive a file by XMODEM. Save it as:"),
    DB_ICON(DISK, 22, 38),
    DB_TXTSTR(16, 70, "Start the download on the BBS first,"),
    DB_TXTSTR(16, 82, "if you haven't already."),
    DB_ICON(OK, 1, 92),
    DB_ICON(CANCEL, 22, 92),
    DB_USRROUT(drawDrive),
    DB_END
};

/* "Drive A: its name" under the list, or under the name */
static void drawDrive(void)
{
    UseSystemFont();
    if (sending)
        PutString(disk, S_TOP + 123, S_LEFT + 8);
    else
        PutString(disk, R_TOP + 54, R_LEFT + 16);
}

static void sendPress(void)
{
    sysDBData = OK;
    RstrFrmDialogue();
}

/* ---------------------------------------------------------------- the list */

/* the directory's sequential files into names (the list's count) */
static void scan(void)
{
    struct tr_se ts;
    unsigned char i, k, *e;

    list.count = 0;
    ts.track = DIR_HEAD[0];
    ts.sector = DIR_HEAD[1];
    while (ts.track && !GetBlock(&ts, (char *)dirBlk)) {
        for (i = 0; i < 8; ++i) {
            e = dirBlk + 2 + i * 32;
            if (!e[0] || e[21] || list.count == MAX_FILES)     /* (empty, VLIR) */
                continue;
            for (k = 0; k < 16 && e[3 + k] != 0xa0; ++k)
                names[list.count][k] = e[3 + k];
            names[list.count++][k] = 0;
        }
        ts.track = dirBlk[0];
        ts.sector = dirBlk[1];
    }
}

static void row(unsigned char n, unsigned char y, unsigned left, unsigned right)
{
    (void)right;
    PutString(names[n], y, left);
}

void x_text_fit(const char *s, unsigned char y, unsigned x, unsigned width)    /* (the list's: not used) */
{
    (void)s; (void)y; (void)x; (void)width;
}

static void opened(unsigned char n)     /* (a double click, RETURN: Send) */
{
    (void)n;
    sendPress();
}

static void listKey(void)
{
    x_list_key(&list, keyData);
}

static void listClick(void)
{
    if (!(mouseData & 0x80))
        x_list_click(&list);
}

static void sendDraw(void)
{
    ui_rect(L_TOP - 1, L_BOT + 1, L_LEFT - 1, L_RIGHT + 1);
    FrameRectangle(0xff);
    x_list_draw(&list);
    drawDrive();
    keyVector = listKey;
}

/* the file chosen (sending: found, not VLIR; receiving: not there, or replaced): 1 */
static unsigned char check(void)
{
    if (sending) {
        if (FindFile(xm_name)) {
            ui_message("There's no file of that name.", xm_name);
            return 0;
        }
        if (DE[21]) {
            ui_message("That's a GEOS program or document:", "only plain files can be sent.");
            return 0;
        }
        xm_first.track = DE[1];
        xm_first.sector = DE[2];
        return 1;
    }
    if (!FindFile(xm_name)) {
        if (DlgBoxYesNo("There's a file of that name.", "Replace it?") != YES)
            return 0;
        if (DeleteFile(xm_name)) {
            ui_message("Couldn't delete it.", xm_name);
            return 0;
        }
    }
    return 1;
}

unsigned char xm_ask(unsigned char send)
{
    unsigned char r, home = curDrive, other, ok = 0;

    xm_sending = sending = send;
    xm_name[0] = 0;
    for (;;) {
        strcpy(disk, "Drive A: ");
        disk[6] += curDrive - 8;
        for (r = 0; r < 16 && DISK_NAME[r] != 0xa0; ++r)
            disk[9 + r] = DISK_NAME[r];
        disk[9 + r] = 0;
        r5 = (unsigned)xm_name;
        if (send) {
            x_list_init(&list, &area);
            list.draw = row;
            list.opened = opened;
            scan();
            list.sel = list.count ? 0 : 0xff;
            r = DoDlgBox(&sendDialog);
            if (list.sel != 0xff)
                strcpy(xm_name, names[list.sel]);
        } else {
            r = DoDlgBox(&recvDialog);
        }
        if (r != DISK)
            break;
        other = curDrive ^ 1;           /* (8 and 9: drives A and B) */
        if (((unsigned char *)0x848e)[other - 8])     /* (driveType: is there one) */
            SetDevice(other);
        OpenDisk();
    }
    /* OK; RETURN in the name (GEOS ends the dialog with DBGETSTRING for it: it was taken for Cancel) */
    if ((r == OK || r == DBGETSTRING) && xm_name[0])
        ok = check();
    xm_drive = curDrive;
    if (curDrive != home) {             /* (the program's drive: its records) */
        SetDevice(home);
        OpenDisk();
    }
    return ok;
}
