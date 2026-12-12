/*
 * CVT Install: a convert (.cvt) file on a GEOS disk made into the GEOS file it holds, a program, a desk accessory,
 * a font, a document. A .cvt is how a GEOS file travels where only plain files go: the FujiNet Terminal's XMODEM
 * downloads, a file DOS File Copy took off an Atari DOS disk, a PC's folder through geos-tnfsd's plain files.
 *
 * The list: the disk's plain (sequential) files that start as a convert file does, by the GEOS file each makes.
 * Install writes it on the same disk as the GEOS Store does a download (common/cvt.c): the blocks as they're read,
 * the directory entry and PutDirHead last, so a failure leaves the disk as it was; then it offers to delete the
 * convert file. A GEOS file of that name already there is replaced (asked).
 *
 * XMODEM fills a file's last block with ^Z ($1A), and the terminal takes them all off: a VLIR file's last record
 * that really ended in $1As comes a few bytes short. Those bytes can only have been $1A: they're put back.
 */

#include <geos.h>
#include <string.h>
#include <stdio.h>
#include "ui.h"
#include "cvt.h"

#define VERSION "1.0"

#define DIR_HEAD ((unsigned char *)0x8200)  /* curDirHead */
#define DISK_NAME (DIR_HEAD + 0x90)
#define MAX_FILES 64

struct cfile {
    char file[17];              /* the convert file's name */
    char name[17];              /* the GEOS file in it */
    unsigned blocks;            /* the GEOS file's (as the convert file says) */
    unsigned src;               /* the convert file's */
    struct tr_se ts;            /* its first block */
    unsigned char type;         /* the GEOS file's type */
};

/* free memory: the list, then two blocks (a directory block, a file's block); common/cvt.c's state at $7800 */
#define files ((struct cfile *)FREE_RAM)
#define dirblk ((unsigned char *)FREE_RAM + 0x1000)
#define blk ((unsigned char *)FREE_RAM + 0x1100)
typedef char fits[(MAX_FILES * sizeof(struct cfile) <= 0x1000 && FREE_RAM + 0x1200 <= CVT_RAM) ? 1 : -1];

static struct window win = { 18, 194, 4, 315 };
static struct window listArea;
static ui_list list;
static unsigned char home;
static char line[80];
static char driveLabel[2][12];

static void menuInfo(void);
static void menuInstall(void);
static void menuDelete(void);
static void menuQuit(void);
static void __fastcall__ menuDrive(unsigned char n);   /* GEOS passes the item in A */

static struct menu geosMenu = {
    { 0, 0, 0, 0 }, 1 | VERTICAL,
    { { "CVT Install info", MENU_ACTION, menuInfo } }
};

static struct menu fileMenu = {
    { 0, 0, 0, 0 }, 3 | VERTICAL,
    {
        { "install", MENU_ACTION, menuInstall },
        { "delete .cvt file", MENU_ACTION, menuDelete },
        { "quit", MENU_ACTION, menuQuit },
    }
};

static struct menu driveMenu = {
    { 0, 0, 0, 0 }, 2 | VERTICAL,
    {
        { driveLabel[0], MENU_ACTION, (void *)menuDrive },
        { driveLabel[1], MENU_ACTION, (void *)menuDrive },
    }
};

static struct menu mainMenu = {
    { 0, UI_MENU_H - 1, 0, 0 }, 3 | HORIZONTAL,
    {
        { "geos", SUB_MENU, &geosMenu },
        { "file", SUB_MENU, &fileMenu },
        { "drive", SUB_MENU, &driveMenu },
    }
};

static unsigned char hasDriveB(void)
{
    return *(unsigned char *)0x848f != 0;     /* driveType for drive 9 */
}

/* a name from a directory entry's 16 bytes, padded with $a0 */
static void name16(char *out, const unsigned char *p)
{
    unsigned char k;
    for (k = 0; k < 16 && p[k] != 0xa0 && p[k]; ++k)
        out[k] = p[k];
    out[k] = 0;
}

static const char *typeName(unsigned char t)
{
    switch (t) {
    case APPLICATION: return "an application";
    case DESK_ACC: return "a desk accessory";
    case APPL_DATA: return "a document";
    case DATA: return "a data file";
    case FONT: return "a font";
    case PRINTER: return "a printer driver";
    case INPUT_DEVICE: return "an input driver";
    case AUTO_EXEC: return "an auto-exec file";
    case SYSTEM: return "a system file";
    }
    return "a GEOS file";
}

/* the disk's convert files: its sequential files whose first block starts as one */
static void scan(void)
{
    struct tr_se ts, f;
    unsigned char i, n = 0, dirs = 0, *e;
    struct cfile *c;

    ui_status(&win, "Looking for convert files...");
    GetDirHead();
    ts.track = DIR_HEAD[0];
    ts.sector = DIR_HEAD[1];
    while (ts.track && ++dirs < 128 && !GetBlock(&ts, (char *)dirblk)) {
        for (i = 0; i < 8 && n < MAX_FILES; ++i) {
            e = dirblk + 2 + i * 32;
            if (!e[0] || e[21] || !e[1])
                continue;
            f.track = e[1];
            f.sector = e[2];
            /* a first block of 256 bytes: the convert file's directory entry and its "formatted GEOS file" */
            if (GetBlock(&f, (char *)blk) || !blk[0] || memcmp(blk + 2 + 33, " formatted GEOS file", 20))
                continue;
            c = &files[n++];
            name16(c->file, e + 3);
            name16(c->name, blk + 2 + 3);
            c->src = e[28] | e[29] << 8;
            c->blocks = blk[2 + 28] | blk[2 + 29] << 8;
            c->ts = f;
            c->type = blk[2 + 22];
        }
        ts.track = dirblk[0];
        ts.sector = dirblk[1];
    }
    list.count = n;
    list.sel = n ? 0 : 0xff;
    if (list.top >= n)
        list.top = 0;
}

/* the columns: the GEOS file, the convert file it's in, the size */
#define COL_FILE 130
#define COL_SIZE 296

static const char *item(unsigned char n)
{
    return files[n].name;
}

static void row(unsigned char n, unsigned char y, unsigned left, unsigned right)
{
    (void)right;
    ui_text_fit(files[n].name, y, left, COL_FILE - 6);
    ui_text_fit(files[n].file, y, left + COL_FILE, COL_SIZE - COL_FILE - 36);
    sprintf(line, "%uK", (files[n].blocks + 3) / 4);
    ui_text_fit(line, y, left + COL_SIZE - ui_width(line), 34);
}

static void header(void)
{
    unsigned left = listArea.left + 2;
    unsigned char y = listArea.top - 4;
    ui_text_fit("Installs as", y, left, 100);
    ui_text_fit("Convert file", y, left + COL_FILE, 100);
    ui_text_fit("Size", y, left + COL_SIZE - ui_width("Size"), 30);
    HorizontalLine(0xff, listArea.top - 2, listArea.left, listArea.right);
}

static void show(void)
{
    static char nm[17];
    GetDirHead();
    name16(nm, DISK_NAME);
    sprintf(line, "CVT Install - drive %c: %s, %uK free", 'A' + curDrive - 8, nm, CalcBlksFree() / 4);
    ui_window(&win, line);
    header();
    ui_list_draw(&list);
    ui_status(&win, list.count ? "Double click a file to install it" : "No convert (.cvt) files on this disk");
}

static void labels(void)
{
    unsigned char i;
    for (i = 0; i < 2; ++i)
        sprintf(driveLabel[i], "%cdrive %c", 8 + i == curDrive ? '*' : ' ', 'A' + i);
    driveMenu.number = (hasDriveB() ? 2 : 1) | VERTICAL;
    ui_menu_layout(&mainMenu);
}

static void refresh(void)
{
    labels();
    ui_window(&win, "CVT Install");
    scan();
    show();
}

/* the convert file read, block by block, into common/cvt.c: 0, or the error (CVT_NOT, a disk error) */
static unsigned char copy(struct cfile *c)
{
    struct tr_se ts;
    unsigned n = 0;
    unsigned char len;

    ts = c->ts;
    cvt_begin();
    while (ts.track) {
        if (++n > c->src + 1)
            return CVT_NOT;                 /* a chain that doesn't end */
        if (GetBlock(&ts, (char *)blk))
            return 0xff;
        len = blk[0] ? 254 : (blk[1] ? blk[1] - 1 : 0);
        if (!cvt_bytes(blk + 2, len))
            return cvt.err;
        ts.track = blk[0];
        ts.sector = blk[1];
        if (!(n & 7)) {
            sprintf(line, "Installing... %uK of %uK", n / 4, (c->src + 3) / 4);
            ui_status(&win, line);
        }
    }
    /* XMODEM's ^Zs taken off the end that were the file's own */
    n = cvt_short();
    if (n && n < 128)
        while (n--)
            cvt_bytes((const unsigned char *)"\x1a", 1);
    return cvt_finish();
}

static void install(unsigned char n)
{
    struct cfile *c = &files[n];
    unsigned char err;

    if (!strcmp(c->name, c->file)) {
        ui_message("The convert file has the GEOS file's name.", "Rename it on DESK TOP first.");
        return;
    }
    if (!FindFile(c->name)) {
        if (DlgBoxYesNo("There's a file of that name. Replace it?", c->name) != YES)
            return;
        if (DeleteFile(c->name)) {
            ui_message("Couldn't delete it.", c->name);
            return;
        }
    } else {
        sprintf(line, "%s, %uK?", c->name, (c->blocks + 3) / 4);
        if (DlgBoxYesNo("Install this GEOS file:", line) != YES)
            return;
    }
    GetDirHead();
    if (CalcBlksFree() < c->blocks + 2) {
        show();
        ui_message("There's no room for it on the disk.", c->name);
        return;
    }
    ui_status(&win, "Installing...");
    err = copy(c);
    if (err) {
        GetDirHead();       /* the blocks given back */
        show();
        ui_message(err == CVT_NOT ? "The convert file is damaged or cut short." :
                   err == FULL_DIRECTORY ? "The directory is full." : "The disk had an error.",
                   curDrive == 9 ? "Is drive B read-only? Nothing was installed." : "Nothing was installed.");
        return;
    }
    show();
    if (DlgBoxYesNo("Installed. Delete the convert file?", c->file) == YES && DeleteFile(c->file))
        ui_message("Couldn't delete it.", c->file);
    scan();
    show();
}

static void picked(unsigned char n)
{
    if (n == 0xff)
        return;
    sprintf(line, "%s: %s, %uK", files[n].name, typeName(files[n].type), (files[n].blocks + 3) / 4);
    ui_status(&win, line);
}

static void opened(unsigned char n)
{
    if (n != 0xff)
        install(n);
}

static void otherPress(void)
{
    if (mouseData & 0x80)
        return;
    ui_list_click(&list);
}

static void keyPress(void)
{
    ui_list_key(&list, keyData);
}

static void menuInfo(void)
{
    GotoFirstMenu();
    ui_about("CVT Install " VERSION, "Convert files made into GEOS files");
}

static void menuInstall(void)
{
    GotoFirstMenu();
    if (list.sel == 0xff)
        ui_message("Pick a file in the list first.", "");
    else
        install(list.sel);
}

static void menuDelete(void)
{
    unsigned char n = list.sel;
    GotoFirstMenu();
    if (n == 0xff) {
        ui_message("Pick a file in the list first.", "");
        return;
    }
    if (DlgBoxYesNo("Delete this convert file?", files[n].file) != YES)
        return;
    if (DeleteFile(files[n].file))
        ui_message("Couldn't delete it.", files[n].file);
    scan();
    show();
}

static void menuQuit(void)
{
    if (curDrive != home) {
        SetDevice(home);                /* DESK TOP is there */
        OpenDisk();
    }
    EnterDeskTop();
}

static void __fastcall__ menuDrive(unsigned char n)
{
    GotoFirstMenu();
    if (8 + n == curDrive)
        return;
    SetDevice(8 + n);
    if (OpenDisk()) {
        ui_message("Can't open the disk in that drive.", "");
        SetDevice(8 + !n);
        OpenDisk();
    }
    list.top = 0;
    refresh();
}

void main(void)
{
    ui_background();
    home = curDrive;
    labels();
    ui_menu(&mainMenu);
    listArea.top = win.top + 27;      /* under the columns' names */
    listArea.bot = win.bot - 14;
    listArea.left = win.left + 4;
    listArea.right = win.right - 4;
    ui_list_init(&list, &listArea);
    list.item = item;
    list.draw = row;
    list.picked = picked;
    list.opened = opened;
    otherPressVec = otherPress;
    keyVector = keyPress;
    refresh();
    MainLoop();
}
