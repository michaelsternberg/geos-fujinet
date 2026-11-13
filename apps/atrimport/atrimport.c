/*
 * ATR Import for GEOS: an Atari disk in D2:, D3: or D4: (FujiNet's, or a real drive) read into a disk image
 * (.ATR) on a GEOS disk, for the FujiNet Terminal to send, or for FujiNet or a PC to use (on a geos-tnfsd drive
 * it's the folder's plain DISK001.ATR). ATR Export's form, the other way round; one of the Atari Disk Tools.
 *
 * The form: the source drive (a box clicked round D2: D3: D4:; what the drive answered under it), the target
 * file (its name in a box, clicked to type another; the GEOS drive beside it, A or B, its disk and free space
 * under it), "Stop at an unreadable sector", and Close and Import (Stop while reading, a progress bar beside).
 * Why it can't be done comes up as a dialog when Import is pressed.
 *
 * Floppies only: single density (720 sectors of 128 bytes), enhanced (1040 of 128), double (720 of 256),
 * double-sided double (1440 of 256). The image: the ATR header, then the sectors, a double density disk's
 * first three (the boot sectors, 128 bytes on the wire) in 128 bytes each, as most ATRs have them. It's written
 * as it's read, block by block, as the terminal saves a download (common/disk.s): a GEOS data file, class "ATR
 * Image", its own icon; nothing is on the disk until the end (anything wrong: GetDirHead gives the blocks back).
 * A sector that can't be read: the import stops, or (unticked) it's filled with zeros and noted, in the message
 * at the end and in the file's info.
 */

#include <geos.h>
#include <string.h>
#include <stdlib.h>
#include "fujinet.h"
#include "ui.h"
#include "atrimage_icon.h"                  /* (build/icons: icons/atrimage.txt) */

#define VERSION "1.0"

#define DIR_HEAD ((unsigned char *)0x8200)  /* curDirHead */
#define DISK_NAME (DIR_HEAD + 0x90)
#define DRIVE_TYPE ((unsigned char *)0x848e)
#define SCREEN ((unsigned char *)0xa038)    /* GEOS's screen, 40 bytes a line (greying a button) */
#define CLASS "ATR Image   V1.0"
#define MAX_BAD 8                           /* bad sectors listed (the rest counted) */

/* common/disk.s */
unsigned char __fastcall__ disk_alloc(struct tr_se *ts);
unsigned char disk_free_slot(void);
extern struct tr_se disk_slot_ts;

static struct window win = { 22, 190, 8, 311 };

/* the form */
#define LABEL_X 20
#define BOX_X 112
#define SRC_Y 52                            /* the source drive */
#define SRC_R 152
#define DISK_Y 66
#define TGT_Y 92                            /* the target file, its GEOS drive beside it */
#define TGT_R 222
#define GDRV_L 230
#define GDRV_R 270
#define GEOS_Y 106
#define HALT_Y 128
#define BTN_T 141
#define BTN_B (BTN_T + 14)
#define CLOSE_L 176
#define CLOSE_R 231
#define IMPORT_L 240
#define IMPORT_R 295
#define BAR_T 167
#define BAR_B 175
#define BAR_L 20
#define BAR_R 200

/* the source */
static unsigned char source = 3;            /* D2: to D4: */
static unsigned char answered, has_percom, disk_dd, disk_ok;
static unsigned disk_sectors;
static unsigned char status[4], percom[12];

/* the target */
static char name[17] = "DISK001.ATR";
static unsigned char halt_bad = 1;
static unsigned char reading;

/* writing the file */
static unsigned char blk[256], used, err;
static struct tr_se cur, first, next;
static unsigned nblocks;
static unsigned char sec[256];
static unsigned bad[MAX_BAD], nbad;

static char line[80];
static char num[12];

static void menuInfo(void);
static void menuQuit(void);

static struct menu geosMenu = {
    { 0, 0, 0, 0 }, 1 | VERTICAL,
    { { "ATR Import info", MENU_ACTION, menuInfo } }
};

static struct menu fileMenu = {
    { 0, 0, 0, 0 }, 1 | VERTICAL,
    { { "quit", MENU_ACTION, menuQuit } }
};

static struct menu mainMenu = {
    { 0, UI_MENU_H - 1, 0, 0 }, 2 | HORIZONTAL,
    {
        { "geos", SUB_MENU, &geosMenu },
        { "file", SUB_MENU, &fileMenu },
    }
};

/* ---------------------------------------------------------------- drawing (as ATR Export's) */

static void cat_num(unsigned long n)
{
    strcat(line, ultoa(n, num, 10));
}

static void cat_format(unsigned char big, unsigned n)
{
    strcat(line, big ? (n == 1440 ? "double-sided double density, " : "double density, ")
                     : n == 1040 ? "enhanced density, " : n == 720 ? "single density, " : "128-byte sectors, ");
    cat_num(n);
    strcat(line, " sectors");
}

static void blank(unsigned char top, unsigned char bot, unsigned left, unsigned right)
{
    SetPattern(0);
    ui_rect(top, bot, left, right);
    Rectangle();
}

static void box(unsigned char y, unsigned left, unsigned right, const char *text)
{
    blank(y - 9, y + 3, left, right);
    PutString((char *)text, y, left + 4);
    ui_rect(y - 9, y + 3, left, right);
    FrameRectangle(0xff);
}

static void button(unsigned char top, unsigned left, unsigned right, const char *label, unsigned char grey)
{
    unsigned char y, x, bot = top + 14;
    unsigned char *p;

    blank(top, bot + 1, left, right + 1);
    ui_rect(top, bot - 1, left, right - 1);
    FrameRectangle(0xff);
    HorizontalLine(0xff, bot, left + 1, right);
    VerticalLine(0xff, top + 1, bot, right);
    PutString(CBOLDON, 0, 0);
    PutString((char *)label, top + 10, left + (right - left - ui_width(label)) / 2);
    PutString(CPLAINTEXT, 0, 0);
    if (grey)
        for (y = top; y <= bot; ++y) {
            p = SCREEN + y * 40u;
            for (x = left >> 3; x <= right >> 3; ++x)
                p[x] &= y & 1 ? 0xaa : 0x55;
        }
}

static void choice_arrow(unsigned char y, unsigned right)
{
    right -= 6;
    y -= 3;
    VerticalLine(0xff, y - 2, y + 2, right);
    VerticalLine(0xff, y - 1, y + 1, right + 1);
    VerticalLine(0xff, y, y, right + 2);
}

/* a floppy's size: sectors of 128 bytes or 256 (big) */
static unsigned char floppy(unsigned char big, unsigned n)
{
    return big ? n == 720 || n == 1440 : n == 720 || n == 1040;
}

static void drawSource(void)
{
    strcpy(line, "D2:");
    line[1] += source - 2;
    box(SRC_Y, BOX_X, SRC_R, line);
    choice_arrow(SRC_Y, SRC_R);
    blank(DISK_Y - 8, DISK_Y + 2, BOX_X, win.right - 4);
    if (source == 2 && DRIVE_TYPE[1])
        strcpy(line, "GEOS's drive B");
    else if (!answered)
        strcpy(line, "No answer: no drive, or nothing mounted");
    else if (!disk_ok)
        strcpy(line, "No disk, or not formatted");
    else {
        line[0] = 0;
        cat_format(disk_dd, disk_sectors);
        if (floppy(disk_dd, disk_sectors)) {
            strcat(line, ", ");
            cat_num(disk_dd ? disk_sectors / 4 : disk_sectors / 8);
            strcat(line, "K");
        }
    }
    ui_text(line, DISK_Y, BOX_X);
}

static void drawTarget(void)
{
    unsigned char k;

    box(TGT_Y, BOX_X, TGT_R, name);
    strcpy(line, "A");
    line[0] += curDrive - 8;
    box(TGT_Y, GDRV_L, GDRV_R, line);
    if (DRIVE_TYPE[1])                      /* (another drive to go to: the arrow) */
        choice_arrow(TGT_Y, GDRV_R);
    blank(GEOS_Y - 8, GEOS_Y + 2, BOX_X, win.right - 4);
    strcpy(line, "Drive A: ");
    line[6] += curDrive - 8;
    for (k = 0; k < 16 && DISK_NAME[k] != 0xa0; ++k)
        line[9 + k] = DISK_NAME[k];
    line[9 + k] = 0;
    strcat(line, ", ");
    cat_num(CalcBlksFree() / 4);            /* (254-byte blocks: about 4 a K) */
    strcat(line, "K free");
    ui_text(line, GEOS_Y, BOX_X);
    blank(HALT_Y - 8, HALT_Y + 2, LABEL_X, win.right - 4);
    ui_checkbox(HALT_Y - 7, LABEL_X, halt_bad);
    ui_text("Stop at an unreadable sector", HALT_Y, LABEL_X + 12);
}

static void drawButtons(void)
{
    button(BTN_T, CLOSE_L, CLOSE_R, "Close", reading);
    button(BTN_T, IMPORT_L, IMPORT_R, reading ? "Stop" : "Import", 0);
}

static unsigned total(void)
{
    return disk_sectors;
}

static void bar(unsigned done)
{
    unsigned x;

    blank(BAR_T - 1, BAR_B + 2, BAR_L, win.right - 4);
    if (!reading)
        return;
    ui_rect(BAR_T, BAR_B, BAR_L, BAR_R);
    FrameRectangle(0xff);
    x = BAR_L + (unsigned)((unsigned long)(BAR_R - BAR_L) * done / total());
    if (x > BAR_L) {
        SetPattern(1);
        ui_rect(BAR_T, BAR_B, BAR_L, x);
        Rectangle();
    }
    strcpy(line, "sector ");
    cat_num(done);
    strcat(line, " of ");
    cat_num(total());
    ui_text(line, BAR_B, BAR_R + 8);
}

static void show(void)
{
    ui_clear(&win);
    UseSystemFont();
    ui_text("Source drive:", SRC_Y, LABEL_X);
    ui_text("Target ATR file:", TGT_Y, LABEL_X);
    drawSource();
    drawTarget();
    drawButtons();
    bar(0);
}

/* ---------------------------------------------------------------- the source drive */

static unsigned char dev;

static unsigned char sio(unsigned char cmd, unsigned char dir, unsigned char *buf, unsigned len, unsigned n,
                         unsigned char timeout)
{
    return fn_cmd(dev, cmd, dir, buf, len, n & 0xff, n >> 8, timeout);
}

static void probe(void)
{
    dev = 0x30 + source;
    answered = has_percom = disk_ok = 0;
    if (source == 2 && DRIVE_TYPE[1])
        return;
    strcpy(line, "asking D2:...");
    line[8] += source - 2;
    blank(DISK_Y - 8, DISK_Y + 2, BOX_X, win.right - 4);
    ui_text(line, DISK_Y, BOX_X);
    if (sio('S', FN_READ, status, 4, 0, 5) != FN_OK)
        return;
    answered = 1;
    disk_dd = (status[0] & 0x20) != 0;
    if (sio('N', FN_READ, percom, 12, 0, 5) == FN_OK) {
        has_percom = 1;
        disk_sectors = percom[0] * (percom[2] << 8 | percom[3]) * (percom[4] + 1);
        disk_dd = (percom[6] << 8 | percom[7]) == 256;
    } else {
        disk_sectors = status[0] & 0x80 ? 1040 : 720;
    }
    disk_ok = sio('R', FN_READ, sec, 128, 1, 7) == FN_OK;
}

/* ---------------------------------------------------------------- the file */

/* "DISK001.ATR" on, the first not on the drive */
static void free_name(void)
{
    unsigned n;
    for (n = 1; n < 1000; ++n) {
        strcpy(name, "DISK000.ATR");
        name[4] += n / 100;
        name[5] += n / 10 % 10;
        name[6] += n % 10;
        if (FindFile(name))
            return;
    }
}

/* ".ATR" on the end, if it isn't there and there's room */
static void atr_suffix(void)
{
    unsigned char l = strlen(name);
    if (l >= 4 && (name[l - 4] == '.') && (name[l - 3] | 0x20) == 'a' && (name[l - 2] | 0x20) == 't'
        && (name[l - 1] | 0x20) == 'r')
        return;
    if (l <= 12)
        strcat(name, ".ATR");
}

static void ask_name(void)
{
    char typed[17];

    strcpy(typed, name);
    strcpy(line, "(on drive A)");
    line[10] += curDrive - 8;
    if (DlgBoxGetString(typed, 16, "Save the disk image as:", line) == CANCEL || !typed[0])
        return;
    strcpy(name, typed);
    atr_suffix();
}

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

/* bytes into the file's chain (a full block written, linked to the next) */
static void out(const unsigned char *p, unsigned n)
{
    while (n--) {
        if (used == 254) {
            alloc(&next);
            blk[0] = next.track;
            blk[1] = next.sector;
            put_blk();
            cur = next;
            used = 0;
        }
        blk[2 + used++] = *p++;
    }
}

/* the chain ended, its header, the directory entry, the BAM: 0 saved, or a GEOS error */
static unsigned char finish(void)
{
    struct fileheader *h = (struct fileheader *)blk;
    struct tr_se hdr;
    unsigned char off, *e, i;

    blk[0] = 0;
    blk[1] = used + 1;
    put_blk();
    alloc(&hdr);                            /* the header block: a GEOS data file */
    memset(blk, 0, sizeof(blk));
    h->n_block.track = 0;
    h->n_block.sector = 0xff;
    h->icon_desc[0] = 0x83;
    h->icon_desc[1] = 21;
    h->icon_desc[2] = 63 | 0x80;
    memcpy(h->icon_pic, atrimage_icon, sizeof(h->icon_pic));
    h->dostype = 0x83;
    h->type = DATA;
    h->structure = SEQUENTIAL;
    strcpy(h->class_name, CLASS);
    strcpy(h->note, "An Atari disk image (.ATR), made by ATR Import.");
    if (nbad) {                             /* ("Unreadable sectors, zeros: 412 413 500") */
        strcpy(h->note, "Unreadable sectors, zeros:");
        for (i = 0; i < nbad && i < MAX_BAD; ++i) {
            strcat(h->note, " ");
            strcat(h->note, utoa(bad[i], num, 10));
        }
        if (nbad > MAX_BAD)
            strcat(h->note, " ...");
    }
    cur = hdr;
    put_blk();
    if (err)
        return err;
    off = disk_free_slot();
    if (!off)
        return FULL_DIRECTORY;
    e = (unsigned char *)0x8000 + off;      /* (diskBlkBuf: the directory block with the free entry) */
    memset(e, 0, 30);
    e[0] = 0x83;
    e[1] = first.track;
    e[2] = first.sector;
    off = strlen(name);
    for (i = 0; i < 16; ++i)
        e[3 + i] = i < off ? name[i] : 0xa0;
    e[19] = hdr.track;
    e[20] = hdr.sector;
    e[21] = SEQUENTIAL;
    e[22] = DATA;
    memcpy(e + 23, &system_date, 5);
    e[28] = nblocks & 0xff;
    e[29] = nblocks >> 8;
    err = PutBlock(&disk_slot_ts, (char *)0x8000);
    return err ? err : PutDirHead();
}

/* ---------------------------------------------------------------- importing */

static void problem(const char *l1, const char *l2)
{
    ui_message(l1, l2);
}

static char *dn(void)
{
    static char d[4] = "D2:";
    d[1] = '0' + source;
    return d;
}

static void import(void)
{
    unsigned n, len;
    unsigned long bytes;
    unsigned char hdr16[16];

    if (source == 2 && DRIVE_TYPE[1]) {
        problem("D2: is GEOS's drive B (a GEOS disk):", "use D3 or D4.");
        return;
    }
    probe();
    drawSource();
    if (!answered) {
        strcpy(line, "No drive answers as ");
        strcat(line, dn());
        problem(line, "(FujiNet: mount a disk there; a real drive: on, a disk in.)");
        return;
    }
    if (!disk_ok) {
        strcpy(line, "There's no formatted disk in ");
        strcat(line, dn());
        problem(line, "");
        return;
    }
    if (!floppy(disk_dd, disk_sectors)) {
        strcpy(line, "The disk in ");
        strcat(line, dn());
        strcat(line, " isn't a floppy's size");
        problem(line, "(only floppies are imported).");
        return;
    }
    bytes = disk_dd ? 384 + (unsigned long)(disk_sectors - 3) * 256 : (unsigned long)disk_sectors * 128;
    if ((bytes + 16) / 254 + 2 > CalcBlksFree()) {
        strcpy(line, "There isn't room on drive A");
        line[26] += curDrive - 8;
        problem(line, "for the disk image.");
        return;
    }
    if (!FindFile(name)) {
        if (DlgBoxYesNo("There's a file of that name.", "Replace it?") != YES)
            return;
        if (DeleteFile(name)) {
            problem("Couldn't delete it.", name);
            return;
        }
        drawTarget();
    }
    reading = 1;
    drawButtons();
    GetDirHead();
    err = used = 0;
    nblocks = nbad = 0;
    cur.track = cur.sector = 0;
    alloc(&cur);                            /* the chain's first block */
    first = cur;
    memset(hdr16, 0, 16);                   /* the ATR header: $96 $02, the size in 16-byte units, the sector size */
    hdr16[0] = 0x96;
    hdr16[1] = 0x02;
    hdr16[2] = (unsigned char)(bytes >> 4);
    hdr16[3] = (unsigned char)(bytes >> 12);
    hdr16[4] = disk_dd ? 0 : 128;
    hdr16[5] = disk_dd;
    hdr16[6] = (unsigned char)(bytes >> 20);
    out(hdr16, 16);
    for (n = 1; n <= disk_sectors && !err; ++n) {
        if (GetNextChar() == KEY_LARROW     /* ESC, or Stop clicked */
            || (!(mouseData & 0x80) && mouseYPos >= BTN_T && mouseYPos <= BTN_B && mouseXPos >= IMPORT_L
                && mouseXPos <= IMPORT_R))
            break;
        if (n == 1 || !(n & 7))
            bar(n - 1);
        len = disk_dd && n > 3 ? 256 : 128;
        if (sio('R', FN_READ, sec, len, n, 7) != FN_OK) {
            if (halt_bad) {
                strcpy(line, "Sector ");
                cat_num(n);
                strcat(line, " couldn't be read.");
                GetDirHead();               /* (the blocks given back) */
                problem(line, "Nothing was saved.");
                goto done;
            }
            if (nbad < MAX_BAD)
                bad[nbad] = n;
            ++nbad;
            memset(sec, 0, len);
        }
        out(sec, len);
    }
    if (n <= disk_sectors && !err) {
        GetDirHead();
        strcpy(line, "Stopped at sector ");
        cat_num(n);
        strcat(line, ".");
        problem(line, "Nothing was saved.");
        goto done;
    }
    bar(disk_sectors);
    if (err || (err = finish()) != 0) {
        GetDirHead();
        problem(err == FULL_DIRECTORY ? "The directory is full." : err == INSUFF_SPACE ? "The disk is full."
                : "The disk had an error.", "Nothing was saved.");
        goto done;
    }
    strcpy(line, "Saved: ");
    strcat(line, name);
    if (nbad) {                             /* ("3 sectors couldn't be read: zeros in their place.") */
        strcpy((char *)sec, utoa(nbad, num, 10));
        strcat((char *)sec, nbad == 1 ? " sector couldn't be read: zeros in its place."
                                      : " sectors couldn't be read: zeros in their place.");
        problem(line, (char *)sec);
    } else {
        problem(line, "");
    }
    free_name();                            /* (the next one ready: DISK002.ATR) */
done:
    reading = 0;
    drawTarget();
    drawButtons();
    bar(0);
}

/* ---------------------------------------------------------------- clicks */

static unsigned char in(unsigned char top, unsigned char bot, unsigned left, unsigned right)
{
    return mouseYPos >= top && mouseYPos <= bot && mouseXPos >= left && mouseXPos <= right;
}

static void click(void)
{
    if (mouseData & 0x80)
        return;
    if (in(SRC_Y - 9, SRC_Y + 3, BOX_X, SRC_R)) {
        if (++source > 4)
            source = 2;
        drawSource();
        probe();
        drawSource();
    } else if (in(TGT_Y - 9, TGT_Y + 3, BOX_X, TGT_R)) {
        ask_name();
        drawTarget();
    } else if (in(TGT_Y - 9, TGT_Y + 3, GDRV_L, GDRV_R) && DRIVE_TYPE[1]) {
        SetDevice(curDrive ^ 1);            /* (8 and 9: drives A and B) */
        OpenDisk();
        free_name();
        drawTarget();
    } else if (in(HALT_Y - 8, HALT_Y + 2, LABEL_X, LABEL_X + 150)) {
        halt_bad ^= 1;
        drawTarget();
    } else if (in(BTN_T, BTN_B, CLOSE_L, CLOSE_R)) {
        EnterDeskTop();
    } else if (in(BTN_T, BTN_B, IMPORT_L, IMPORT_R)) {
        import();
    }
}

/* ---------------------------------------------------------------- the program */

static void menuInfo(void)
{
    GotoFirstMenu();
    ui_about("ATR Import " VERSION, "an Atari disk to a disk image");
}

static void menuQuit(void)
{
    EnterDeskTop();
}

void main(void)
{
    ui_background();
    ui_window(&win, "ATR Import");
    ui_menu(&mainMenu);
    if (!fn_present()) {
        fn_error = FN_NODRIVER;
        ui_error("ATR Import reads disks through");
        EnterDeskTop();
    }
    if (!DRIVE_TYPE[1])                     /* (D2: when GEOS has no drive B, else D3:) */
        source = 2;
    free_name();
    show();
    probe();
    drawSource();
    otherPressVec = click;
    MainLoop();
}
