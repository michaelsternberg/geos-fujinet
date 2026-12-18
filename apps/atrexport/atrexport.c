/*
 * ATR Export for GEOS: a disk image (.ATR) that's a GEOS file, as the FujiNet Terminal saves a download, written
 * to an Atari disk, sector by sector: a disk FujiNet has mounted in D2:, D3: or D4:, or a real drive. One of the
 * Atari Disk Tools (ATR Import, the other way, is to come).
 *
 * One window, a form: the source image (its name in a box, Browse... for the file list; what it holds under it),
 * the target drive (a box clicked round D2: D3: D4:; what the drive answered under it), "Format Dn:", and Close
 * and Export (Stop while writing, a progress bar beside). Why it can't be done comes up as a dialog when Export
 * is pressed.
 *
 * The image: an ATR's 16-byte header ($96 $02, its size in 16-byte units, the sector size) and its sectors. A
 * double density image keeps its first three sectors (the boot sectors, 128 bytes on the wire) in 128 bytes, or
 * (less often) in 256: told apart by the size. XMODEM pads a download's end with ^Z ($1A) and the terminal takes
 * them off, so an image whose own last bytes were $1A arrives that many short: they're put back.
 *
 * The disk, before anything is written:
 *   - never D1: (GEOS's boot disk); D2: only when GEOS isn't using it as drive B; never a GEOS disk (its header,
 *     SIO sector 369 on a big disk or 4 on a small one, says "GEOS format");
 *   - its sector size and count (the drive's status, and PERCOM's configuration if it answers: FujiNet, an XF551
 *     or an upgraded 1050 do, a stock 1050 doesn't, its status telling single from enhanced density) fit the
 *     image's; or it's formatted first to the image's geometry, known from its size: single density 40x18x1,
 *     enhanced 40x26x1, double 40x18x1, double-sided double 40x18x2 (also 80 tracks single-sided: taken as two
 *     sides, the XF551's). A drive with PERCOM is told the geometry, then formats; without, single density is
 *     '!', enhanced '"' (a 1050's), double can't be had. FujiNet's format only answers (no bad sectors): its image
 *     is left as it was, its size kept;
 *   - then it's confirmed. Stop (or ESC) stops the writing.
 *
 * "Skip empty sectors" (under Format, only while it's ticked: on a disk not formatted first an old sector would show
 * through; ticked to start with): after a format, a sector of the image that's all $00 isn't written, as the format
 * left it so and checked it reads. Only when the format is seen to clear the disk, whatever the drive is (a real
 * one, an SIO2SD, SIO2PC, an emulator's): a disk that already has the image's geometry gets a pattern in the image's
 * last sector first, and after formatting that sector has to read back all $00 (a format that changes nothing
 * leaves the pattern; a blank floppy's format has written every sector), else every sector is written and the
 * finished message says so. On FujiNet's drives (an image in the drive's slot) the format changes nothing: there a
 * note says every sector is written, in place of the checkbox.
 */

#include <geos.h>
#include <string.h>
#include <stdlib.h>
#include "fujinet.h"
#include "ui.h"

#define VERSION "1.2"

#define DIR_HEAD ((unsigned char *)0x8200)  /* curDirHead: the directory's first block at 0, 1 */
#define DISK_NAME (DIR_HEAD + 0x90)
#define DE ((unsigned char *)0x8400)        /* dirEntryBuf: FindFile's */
#define DRIVE_TYPE ((unsigned char *)0x848e)
#define SCREEN ((unsigned char *)0xa038)    /* GEOS's screen, 40 bytes a line (greying a button) */
#define MAX_FILES 144
#define SUB 0x1a

static struct window win = { 22, 190, 8, 311 };

/* the form: a row's text baseline, the boxes and buttons */
#define LABEL_X 20
#define BOX_X 112
#define SRC_Y 52                            /* the source's box: SRC_Y - 9 .. SRC_Y + 3 */
#define SRC_R 222
#define BROWSE_T (SRC_Y - 11)            /* Browse..., on the source's row */
#define BROWSE_L 230
#define BROWSE_R 295
#define INFO_Y 66
#define TGT_Y 92
#define TGT_R 152
#define DISK_Y 106
#define FMT_Y 128
#define SKIP_Y 142                          /* Skip empty sectors, under Format, its box under Format's */
#define BTN_T 155                           /* Close and Export */
#define BTN_B (BTN_T + 14)
#define CLOSE_L 176
#define CLOSE_R 231
#define EXPORT_L 240
#define EXPORT_R 295
#define BAR_T (BTN_T + 3)                   /* the progress bar, left of the buttons; its "sector n of m" on DISK_Y */
#define BAR_B (BAR_T + 8)
#define BAR_L 20
#define BAR_R 160

/* the image */
static char name[17];                       /* its GEOS name, "" none */
static unsigned char drive;                 /* the GEOS drive it's on (8, 9) */
static char src_disk[17];                   /* that drive's disk's name */
static unsigned char dd;                    /* 256-byte sectors */
static unsigned char packed;                /* (dd) its first three sectors in 128 bytes */
static unsigned sectors;
static unsigned long size;                  /* its data, after the header */

/* the target */
static unsigned char target = 3;            /* D2: to D4: */
static unsigned char format_it;
static unsigned char skip_empty = 1;        /* (only when formatting) */
static unsigned skipped;                    /* empty sectors not written */
static unsigned char not_empty;             /* the format didn't clear the disk: every sector written */
static unsigned char marked;                /* the pattern written to the image's last sector, before formatting */
static unsigned char answered;              /* the drive answered its status */
static unsigned char has_percom;            /* and PERCOM's configuration */
static unsigned char disk_dd, disk_ok;      /* 256-byte sectors; sector 1 read (a formatted disk is in) */
static unsigned char is_geos;               /* GEOS's drive B, or a GEOS disk */
static unsigned char on_fujinet;            /* FujiNet's (an image in its slot): its format changes nothing */
static fn_drive slots[FN_DRIVES];
static unsigned disk_sectors;
static unsigned char status[4], percom[12];

/* the image as a stream of bytes: its chain, a block at a time */
static struct tr_se cur;
static unsigned char blk[256], used, have;
static unsigned padded;                     /* $1A put back at the end */
static unsigned char sec[256];
static unsigned char writing;

static char line[80];
static char num[12];

static void menuInfo(void);
static void menuOpen(void);
static void menuQuit(void);
static void browse(void);

static struct menu geosMenu = {
    { 0, 0, 0, 0 }, 1 | VERTICAL,
    { { "ATR Export info", MENU_ACTION, menuInfo } }
};

static struct menu fileMenu = {
    { 0, 0, 0, 0 }, 2 | VERTICAL,
    {
        { "open image...", MENU_ACTION, menuOpen },
        { "quit", MENU_ACTION, menuQuit },
    }
};

static struct menu mainMenu = {
    { 0, UI_MENU_H - 1, 0, 0 }, 2 | HORIZONTAL,
    {
        { "geos", SUB_MENU, &geosMenu },
        { "file", SUB_MENU, &fileMenu },
    }
};

/* ---------------------------------------------------------------- drawing */

static void cat_num(unsigned long n)
{
    strcat(line, ultoa(n, num, 10));
}

/* "double density, 720 sectors" (sector size, count) into line, after what's there */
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

/* a box with text in it (the source's name, the target drive) */
static void box(unsigned char y, unsigned left, unsigned right, const char *text)
{
    blank(y - 9, y + 3, left, right);
    PutString((char *)text, y, left + 4);
    ui_rect(y - 9, y + 3, left, right);
    FrameRectangle(0xff);
}

/* greyed: the area's pixels thinned to a checkerboard (GEOS has no grey), whole bytes */
static void thin(unsigned char top, unsigned char bot, unsigned left, unsigned right)
{
    unsigned char y, x;
    unsigned char *p;

    for (y = top; y <= bot; ++y) {
        p = SCREEN + y * 40u;
        for (x = left >> 3; x <= right >> 3; ++x)
            p[x] &= y & 1 ? 0xaa : 0x55;
    }
}

/* a button as GEOS draws its own, 15 lines from top: a frame, a shadow right and below, the label bold in the
   middle; greyed, its pixels thinned to a checkerboard (GEOS has no grey) */
static void button(unsigned char top, unsigned left, unsigned right, const char *label, unsigned char grey)
{
    unsigned char bot = top + 14;

    blank(top, bot + 1, left, right + 1);
    ui_rect(top, bot - 1, left, right - 1);
    FrameRectangle(0xff);
    HorizontalLine(0xff, bot, left + 1, right);
    VerticalLine(0xff, top + 1, bot, right);
    PutString(CBOLDON, 0, 0);
    PutString((char *)label, top + 10, left + (right - left - ui_width(label)) / 2);
    PutString(CPLAINTEXT, 0, 0);
    if (grey)
        thin(top, bot, left, right);
}

/* the small arrow at a choice box's right: it goes round when clicked */
static void choice_arrow(unsigned char y, unsigned right)
{
    right -= 6;
    y -= 3;
    VerticalLine(0xff, y - 2, y + 2, right);
    VerticalLine(0xff, y - 1, y + 1, right + 1);
    VerticalLine(0xff, y, y, right + 2);
}

static void drawSource(void)
{
    box(SRC_Y, BOX_X, SRC_R, name[0] ? name : "(none)");
    blank(INFO_Y - 8, INFO_Y + 2, BOX_X, win.right - 4);
    if (name[0]) {
        line[0] = 0;
        cat_format(dd, sectors);
        strcat(line, drive == 8 ? ", drive A: " : ", drive B: ");
        strcat(line, src_disk);
    } else {
        strcpy(line, "Browse... for a disk image (.ATR)");
    }
    ui_text(line, INFO_Y, BOX_X);
}

#define SKIP_TEXT "Skip empty sectors"

/* Skip empty sectors is offered: formatting, not on FujiNet */
static unsigned char can_skip(void)
{
    return format_it && !on_fujinet;
}

/* the right end of Skip empty sectors (its box and text) */
static unsigned skip_right(void)
{
    return LABEL_X + 12 + ui_width(SKIP_TEXT);
}

static void drawTarget(void)
{
    strcpy(line, "D2:");
    line[1] += target - 2;
    box(TGT_Y, BOX_X, TGT_R, line);
    choice_arrow(TGT_Y, TGT_R);
    blank(DISK_Y - 8, DISK_Y + 2, BOX_X, win.right - 4);
    if (target == 2 && DRIVE_TYPE[1])
        strcpy(line, "GEOS's drive B");
    else if (!answered)
        strcpy(line, "No answer: no drive, or nothing mounted");
    else if (is_geos)
        strcpy(line, "A GEOS disk");
    else if (!disk_ok) {
        line[0] = 0;
        cat_format(disk_dd, disk_sectors);
        strcat(line, has_percom ? ": not formatted" : ": no disk, or not formatted");
    } else {
        strcpy(line, "Atari disk: ");
        cat_format(disk_dd, disk_sectors);
    }
    ui_text(line, DISK_Y, BOX_X);
    blank(FMT_Y - 8, FMT_Y + 2, LABEL_X, BOX_X + 60);
    ui_checkbox(FMT_Y - 7, LABEL_X, format_it);
    strcpy(line, "Format D2:");
    line[8] += target - 2;
    ui_text(line, FMT_Y, LABEL_X + 12);
    blank(SKIP_Y - 8, SKIP_Y + 2, LABEL_X, win.right - 4);    /* (nothing without Format) */
    if (can_skip()) {
        ui_checkbox(SKIP_Y - 7, LABEL_X, skip_empty);
        ui_text(SKIP_TEXT, SKIP_Y, LABEL_X + 12);
    } else if (format_it) {
        ui_text("FujiNet drive: every sector written", SKIP_Y, LABEL_X + 12);
    }
}

static void drawButtons(void)
{
    button(BTN_T, CLOSE_L, CLOSE_R, "Close", writing);
    button(BTN_T, EXPORT_L, EXPORT_R, writing ? "Stop" : "Export", !name[0]);
}

static void bar(unsigned done)
{
    unsigned x;

    blank(BAR_T - 1, BAR_B + 1, BAR_L, BAR_R + 1);
    if (!writing)
        return;
    ui_rect(BAR_T, BAR_B, BAR_L, BAR_R);
    FrameRectangle(0xff);
    x = BAR_L + (unsigned)((unsigned long)(BAR_R - BAR_L) * done / sectors);
    if (x > BAR_L) {
        SetPattern(1);
        ui_rect(BAR_T, BAR_B, BAR_L, x);
        Rectangle();
    }
    strcpy(line, "Writing sector ");
    cat_num(done);
    strcat(line, " of ");
    cat_num(sectors);
    blank(DISK_Y - 8, DISK_Y + 2, BOX_X, win.right - 4);
    ui_text(line, DISK_Y, BOX_X);
}

static void show(void)
{
    ui_clear(&win);
    UseSystemFont();
    ui_text("Source ATR file:", SRC_Y, LABEL_X);
    ui_text("Target drive:", TGT_Y, LABEL_X);
    button(BROWSE_T, BROWSE_L, BROWSE_R, "Browse...", 0);
    drawSource();
    drawTarget();
    drawButtons();
    bar(0);
}

/* ---------------------------------------------------------------- the target drive */

static unsigned char dev;                   /* $32-$34 */

static unsigned char sio(unsigned char cmd, unsigned char dir, unsigned char *buf, unsigned len, unsigned n,
                         unsigned char timeout)
{
    return fn_cmd(dev, cmd, dir, buf, len, n & 0xff, n >> 8, timeout);
}

static unsigned char read_sector(unsigned n, unsigned len)
{
    return sio('R', FN_READ, sec, len, n, 7) == FN_OK;
}

/* what's in the target drive: answered, its density and size, a disk in it (sector 1), a GEOS disk */
static void probe(void)
{
    dev = 0x30 + target;
    answered = has_percom = disk_ok = is_geos = on_fujinet = 0;
    if (target == 2 && DRIVE_TYPE[1])       /* (GEOS's drive B: not asked) */
        return;
    strcpy(line, "asking D2:...");
    line[8] += target - 2;
    blank(DISK_Y - 8, DISK_Y + 2, BOX_X, win.right - 4);
    ui_text(line, DISK_Y, BOX_X);
    if (sio('S', FN_READ, status, 4, 0, 5) != FN_OK)
        return;
    answered = 1;
    on_fujinet = fn_long_frames() && fn_get_drives(slots) == FN_OK && slots[target - 1].host != FN_NO_HOST;
    disk_dd = (status[0] & 0x20) != 0;
    if (sio('N', FN_READ, percom, 12, 0, 5) == FN_OK) {     /* (PERCOM: FujiNet, an XF551, an upgraded 1050) */
        has_percom = 1;
        disk_sectors = percom[0] * (percom[2] << 8 | percom[3]) * (percom[4] + 1);
        disk_dd = (percom[6] << 8 | percom[7]) == 256;
    } else {
        disk_sectors = status[0] & 0x80 ? 1040 : 720;
    }
    disk_ok = read_sector(1, 128);
    if (disk_ok && disk_dd)                 /* "GEOS format" where a GEOS disk's header is (a big one, a small one) */
        is_geos = (disk_sectors >= 369 && read_sector(369, 256) && !memcmp(sec + 173, "GEOS format", 11))
                  || (read_sector(4, 256) && !memcmp(sec + 173, "GEOS format", 11));
}

/* ---------------------------------------------------------------- choosing the image */

static char names[MAX_FILES][17];
static ui_list list;
static char diskline[26];
static void pickDraw(void);
static void pickClick(void);

#define P_TOP 28
#define P_BOT 159
#define P_LEFT 44
#define P_RIGHT 275
#define L_TOP (P_TOP + 20)
#define L_BOT (P_TOP + 109)
#define L_LEFT (P_LEFT + 8)
#define L_RIGHT (P_LEFT + 167)
static struct window area = { L_TOP, L_BOT, L_LEFT, L_RIGHT };

static const dlgBoxStr pickDialog = {
    DB_SETPOS(1, P_TOP, P_BOT, P_LEFT, P_RIGHT),
    DB_TXTSTR(8, 12, "Which disk image (.ATR)?"),
    DB_ICON(OPEN, 22, 20),
    DB_ICON(DISK, 22, 44),
    DB_ICON(CANCEL, 22, 93),
    DB_USRROUT(pickDraw),
    DB_OPVEC(pickClick),
    DB_END
};

/* the directory's sequential data files and plain ones (an image is one: not a program, not a desk accessory) */
static void scan(void)
{
    struct tr_se ts;
    unsigned char i, k, *e;

    list.count = 0;
    ts.track = DIR_HEAD[0];
    ts.sector = DIR_HEAD[1];
    while (ts.track && !GetBlock(&ts, (char *)blk)) {
        for (i = 0; i < 8; ++i) {
            e = blk + 2 + i * 32;
            if (!e[0] || e[21] || (e[22] && e[22] != DATA) || list.count == MAX_FILES)  /* (empty, VLIR, not data) */
                continue;
            for (k = 0; k < 16 && e[3 + k] != 0xa0; ++k)
                names[list.count][k] = e[3 + k];
            names[list.count++][k] = 0;
        }
        ts.track = blk[0];
        ts.sector = blk[1];
    }
}

static void row(unsigned char n, unsigned char y, unsigned left, unsigned right)
{
    (void)right;
    PutString(names[n], y, left);
}

static void opened(unsigned char n)
{
    (void)n;
    sysDBData = OPEN;
    RstrFrmDialogue();
}

static void pickKey(void)
{
    ui_list_key(&list, keyData);
}

static void pickClick(void)
{
    if (!(mouseData & 0x80))
        ui_list_click(&list);
}

static void pickDraw(void)
{
    ui_rect(L_TOP - 1, L_BOT + 1, L_LEFT - 1, L_RIGHT + 1);
    FrameRectangle(0xff);
    ui_list_draw(&list);
    UseSystemFont();
    PutString(diskline, P_TOP + 123, P_LEFT + 8);
    keyVector = pickKey;
}

/* ---------------------------------------------------------------- reading the image */

static unsigned char next_block(void)
{
    if (!cur.track || GetBlock(&cur, (char *)blk))
        return 0;
    cur.track = blk[0];
    cur.sector = blk[1];
    have = blk[0] ? 254 : blk[1] > 1 ? blk[1] - 1 : 0;
    used = 0;
    return 1;
}

/* n bytes of the image into p; past the file's end, $1A (what XMODEM's padding took): 0 if more than a block of
   them would be needed, or the disk failed */
static unsigned char take(unsigned char *p, unsigned n)
{
    while (n) {
        if (used == have && !next_block()) {
            if (cur.track)                  /* (a disk error, not the end) */
                return 0;
            if ((padded += n) > 1024)
                return 0;
            memset(p, SUB, n);
            return 1;
        }
        *p++ = blk[2 + used++];
        --n;
    }
    return 1;
}

static void rewind_image(void)
{
    FindFile(name);
    cur.track = DE[1];
    cur.sector = DE[2];
    used = have = 0;
    padded = 0;
}

/* the chosen file's header: 1 an ATR this can write */
static unsigned char read_header(void)
{
    unsigned secsize;
    unsigned long count;

    rewind_image();
    if (!take(sec, 16) || padded || sec[0] != 0x96 || sec[1] != 0x02) {
        ui_message("That isn't a disk image (.ATR):", "its first bytes aren't an ATR's.");
        return 0;
    }
    size = ((unsigned long)sec[6] << 16 | sec[3] << 8 | sec[2]) * 16;
    secsize = sec[4] | sec[5] << 8;
    if (secsize != 128 && secsize != 256) {
        ui_message("This image has sectors of another size", "(only 128 and 256 bytes can be written).");
        return 0;
    }
    dd = secsize == 256;
    packed = dd && (size & 255) == 128;
    count = !dd ? size / 128 : packed ? (size - 384) / 256 + 3 : size / 256;
    sectors = count;
    if (!count || count > 65535UL) {
        ui_message("This image's size makes no sense:", "it can't be written.");
        return 0;
    }
    return 1;
}

static void browse(void)
{
    unsigned char r, other, k;

    for (;;) {
        strcpy(diskline, "Drive A: ");
        diskline[6] += curDrive - 8;
        for (k = 0; k < 16 && DISK_NAME[k] != 0xa0; ++k)
            diskline[9 + k] = DISK_NAME[k];
        diskline[9 + k] = 0;
        ui_list_init(&list, &area);
        list.draw = row;
        list.opened = opened;
        scan();
        list.sel = list.count ? 0 : 0xff;
        r = DoDlgBox(&pickDialog);
        if (r != DISK)
            break;
        other = curDrive ^ 1;           /* (8 and 9: drives A and B) */
        if (DRIVE_TYPE[other - 8])
            SetDevice(other);
        OpenDisk();
    }
    if (r == OPEN && list.sel != 0xff) {
        strcpy(name, names[list.sel]);
        drive = curDrive;
        for (k = 0; k < 16 && DISK_NAME[k] != 0xa0; ++k)
            src_disk[k] = DISK_NAME[k];
        src_disk[k] = 0;
        if (!read_header())
            name[0] = 0;
    }
    show();
}

static void menuOpen(void)
{
    GotoFirstMenu();
    browse();
}

/* ---------------------------------------------------------------- exporting */

/* the image's geometry for formatting into percom (from the drive's own, its step rate kept): 0 not a floppy's */
static unsigned char geometry(void)
{
    unsigned char spt, sides = 1;

    if (!dd && sectors == 720)
        spt = 18;
    else if (!dd && sectors == 1040)
        spt = 26;
    else if (dd && sectors == 720)
        spt = 18;
    else if (dd && sectors == 1440) {
        spt = 18;
        sides = 2;
    } else
        return 0;
    percom[0] = 40;
    percom[2] = 0;
    percom[3] = spt;
    percom[4] = sides - 1;
    percom[5] = !dd && sectors == 720 ? 0 : 4;          /* FM, or MFM */
    percom[6] = dd;
    percom[7] = dd ? 0 : 128;
    percom[8] = 0xff;
    return 1;
}

static void problem(const char *l1, const char *l2)
{
    ui_message(l1, l2);
}

/* the drive's letter in a message: "D3:" */
static char *dn(void)
{
    static char d[4] = "D2:";
    d[1] = '0' + target;
    return d;
}

/* sec's first n bytes all $00: 1 yes (n 0: 256) */
static unsigned char empty(unsigned char n)
{
    unsigned char k = 0;

    do {
        if (sec[k])
            return 0;
    } while (++k != n);
    return 1;
}

/* the image's last sector's length on the wire (0: 256) */
static unsigned char last_len(void)
{
    return dd && sectors > 3 ? 0 : 128;
}

/* before formatting: a pattern in the image's last sector, when the disk already has the image's geometry (a
   format that changes nothing would leave it); 1 written */
static unsigned char mark(void)
{
    unsigned char len = last_len();

    if (!disk_ok || disk_dd != dd || disk_sectors < sectors)
        return 0;
    memset(sec, 0xa5, 256);
    return sio('W', FN_WRITE, sec, len ? len : 256, sectors, 10) == FN_OK;
}

/* after formatting: the format cleared the disk (the image's last sector reads back all $00), so an empty sector
   needn't be written */
static unsigned char cleared(void)
{
    unsigned char len = last_len();

    return read_sector(sectors, len ? len : 256) && empty(len);
}

/* formatted to the image's geometry: 1 done */
static unsigned char format_disk(void)
{
    unsigned char cmd = '!';

    if (!geometry()) {
        problem("This image isn't a floppy's size:", "a disk can't be formatted for it.");
        return 0;
    }
    if (has_percom) {
        if (sio('O', FN_WRITE, percom, 12, 0, 5) != FN_OK) {
            strcpy(line, dn());
            strcat(line, " can't be set to this image's format.");
            problem(line, "");
            return 0;
        }
    } else if (dd) {
        strcpy(line, dn());
        strcat(line, " can't do double density");
        problem(line, "(a stock 1050 or 810: the image needs a drive that can).");
        return 0;
    } else if (sectors == 1040) {
        cmd = '"';                          /* (a 1050's enhanced density) */
    }
    blank(DISK_Y - 8, DISK_Y + 2, BOX_X, win.right - 4);
    strcpy(line, "Formatting ");
    strcat(line, dn());
    strcat(line, "...");
    ui_text(line, DISK_Y, BOX_X);
    if (can_skip() && skip_empty)           /* (so that a format that changes nothing shows) */
        marked = mark();
    if (sio(cmd, FN_READ, sec, dd ? 256 : 128, 0, 120) != FN_OK) {
        strcpy(line, dn());
        strcat(line, " couldn't be formatted.");
        problem(line, marked ? "Only its last sector was written." : "Nothing was written.");
        return 0;
    }
    return 1;
}

/* the disk takes the image as it is: 1 yes (else a dialog says why) */
static unsigned char fits(void)
{
    if (!disk_ok) {
        strcpy(line, "There's no formatted disk in ");
        strcat(line, dn());
        problem(line, "(Format it: tick Format.)");
        return 0;
    }
    if (disk_dd != dd) {
        problem(dd ? "The image is double density," : "The image is single density,",
                dd ? "the disk isn't." : "the disk is double density.");
        return 0;
    }
    if (disk_sectors < sectors) {
        strcpy(line, "The disk has ");
        cat_num(disk_sectors);
        strcat(line, " sectors, the image ");
        cat_num(sectors);
        strcat(line, ".");
        problem(line, "It doesn't fit.");
        return 0;
    }
    return 1;
}

/* skip: an empty sector isn't written (the disk just formatted, $00) */
static void write_image(unsigned char skip)
{
    unsigned n;
    unsigned char len;
    char *m;

    skipped = 0;
    rewind_image();
    take(sec, 16);                          /* (the header) */
    for (n = 1; n <= sectors; ++n) {
        if (GetNextChar() == KEY_LARROW     /* ESC, or Stop clicked */
            || (!(mouseData & 0x80) && mouseYPos >= BTN_T && mouseYPos <= BTN_B && mouseXPos >= EXPORT_L
                && mouseXPos <= EXPORT_R))
            break;
        if (n == 1 || !(n & 7))
            bar(n - 1);
        len = dd && n > 3 ? 0 : 128;        /* (0: 256) */
        if (!take(sec, dd && n <= 3 && !packed ? 256 : len ? len : 256)) {
            problem("The image file couldn't be read", "(or it ends too early).");
            return;
        }
        if (skip && empty(len)) {
            ++skipped;
            continue;
        }
        if (sio('W', FN_WRITE, sec, len ? len : 256, n, 10) != FN_OK) {
            strcpy(line, "Sector ");
            cat_num(n);
            strcat(line, " couldn't be written.");
            problem(line, "The disk is only partly written.");
            return;
        }
    }
    if (n <= sectors) {
        strcpy(line, "Stopped at sector ");
        cat_num(n);
        strcat(line, ".");
        problem(line, "The disk is only partly written.");
        return;
    }
    bar(sectors);
    strcpy(line, "Exported: ");
    strcat(line, name);
    strcat(line, " to ");
    strcat(line, dn());
    /* the second line, in brackets, short enough for GEOS's dialog box (about 37 characters): "707 empty sectors
       skipped", or that the format didn't clear the disk; the $1A bytes put back ("3 $1A bytes XMODEM cut, put back") */
    m = (char *)sec + 1;
    *m = 0;
    if (not_empty) {
        strcpy(m, padded ? "not cleared" : "format didn't clear: all written");
    } else if (skipped) {
        strcpy(m, utoa(skipped, num, 10));
        strcat(m, padded ? " empty skipped" : " empty sectors skipped");
    }
    if (padded) {
        if (*m)
            strcat(m, "; ");
        strcat(m, utoa(padded, num, 10));
        strcat(m, skipped || not_empty ? " $1A put back" : " $1A bytes XMODEM cut, put back");
    }
    if (*m) {
        sec[0] = '(';
        strcat(m, ")");
    } else {
        sec[0] = 0;
    }
    ui_message(line, (char *)sec);
}

static void export(void)
{
    if (target == 2 && DRIVE_TYPE[1]) {
        problem("D2: is GEOS's drive B (a GEOS disk):", "it isn't written. Use D3 or D4.");
        return;
    }
    probe();                                /* (the disk may have been changed) */
    drawTarget();
    if (!answered) {
        strcpy(line, "No drive answers as ");
        strcat(line, dn());
        problem(line, "(FujiNet: mount a disk there; a real drive: on, a disk in.)");
        return;
    }
    if (is_geos) {
        strcpy(line, "The disk in ");
        strcat(line, dn());
        strcat(line, " is a GEOS disk.");
        problem(line, "It isn't written.");
        return;
    }
    if (!format_it && !fits())
        return;
    strcpy(line, "Export ");
    strcat(line, name);
    strcat(line, " to ");
    strcat(line, dn());
    strcat(line, "?");
    strcpy((char *)sec, "Warning! ");     /* ("Warning! D3: will be formatted.", or overwritten) */
    strcat((char *)sec, dn());
    strcat((char *)sec, format_it ? " will be formatted." : " will be overwritten.");
    if (DlgBoxOkCancel(line, (char *)sec) != OK)
        return;
    writing = 1;
    drawButtons();
    marked = 0;
    if (format_it) {
        if (!format_disk())
            goto done;
        probe();                            /* (as formatted: FujiNet keeps an image's size) */
        drawTarget();
        if (!fits())
            goto done;
    }
    not_empty = can_skip() && skip_empty && !cleared();
    write_image(can_skip() && skip_empty && !not_empty);
done:
    writing = 0;
    probe();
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
    if (mouseData & 0x80)                   /* (the button let go) */
        return;
    if (in(SRC_Y - 9, SRC_Y + 3, BOX_X, SRC_R) || in(BROWSE_T, BROWSE_T + 14, BROWSE_L, BROWSE_R)) {
        browse();
    } else if (in(TGT_Y - 9, TGT_Y + 3, BOX_X, TGT_R)) {
        if (++target > 4)
            target = 2;
        drawTarget();
        probe();
        drawTarget();
    } else if (in(FMT_Y - 8, FMT_Y + 2, LABEL_X, LABEL_X + 70)) {
        format_it ^= 1;
        drawTarget();
    } else if (can_skip() && in(SKIP_Y - 8, SKIP_Y + 2, LABEL_X, skip_right())) {
        skip_empty ^= 1;
        drawTarget();
    } else if (in(BTN_T, BTN_B, CLOSE_L, CLOSE_R)) {
        EnterDeskTop();
    } else if (in(BTN_T, BTN_B, EXPORT_L, EXPORT_R) && name[0]) {
        export();
    }
}

/* ---------------------------------------------------------------- the program */

static void menuInfo(void)
{
    GotoFirstMenu();
    ui_about("ATR Export " VERSION, "a disk image to an Atari disk");
}

static void menuQuit(void)
{
    EnterDeskTop();
}

void main(void)
{
    ui_background();
    ui_window(&win, "ATR Export");
    ui_menu(&mainMenu);
    if (!fn_present()) {
        fn_error = FN_NODRIVER;
        ui_error("ATR Export writes disks through");
        EnterDeskTop();
    }
    if (!DRIVE_TYPE[1])                     /* (D2: when GEOS has no drive B, else D3:) */
        target = 2;
    show();
    probe();
    drawTarget();
    otherPressVec = click;
    MainLoop();
}
