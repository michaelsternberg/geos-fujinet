/*
 * GEOS Store: install, update and delete GEOS programs from the apps' server (server/geosnet/packages.py)
 *
 *   GET <server>/v1/index?platform=..  INDEX|1, PKG|file|name|class|blocks|category|description...
 *   GET <server>/v1/pkg/<file>?platform=..  the program as a convert (.cvt) file
 *
 * A program is written to the disk as it arrives (a .cvt can be bigger than memory): its blocks are allocated
 * with SetNextFree and written with PutBlock, then the header (and a VLIR file's index), the directory entry,
 * and PutDirHead last. If anything fails before that, GetDirHead drops the allocations.
 * An installed program is told by its name; it's out of date when its GEOS class (name and version) differs.
 */

#include <geos.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "fujinet.h"
#include "ui.h"
#include "prefs.h"

#define VERSION "1.1"
#define MAXPKG 48

/* lib/disk.s */
unsigned char __fastcall__ disk_alloc(struct tr_se *ts);
unsigned char disk_free_slot(void);
extern struct tr_se disk_slot_ts;

static struct window win = { 18, 194, 4, 315 };
static struct window listArea;
static ui_list pkgs;
#define data FREE_RAM                           /* the list of programs: up to $7800 */
#define DATA_SIZE 0x1800
/* the programs' fields, in free memory after the install state (in): see PKG_RAM */
struct pkgtab {
    char *file[MAXPKG], *name[MAXPKG], *cls[MAXPKG], *cat[MAXPKG], *desc[MAXPKG];
};
#define ptab (*(struct pkgtab *)PKG_RAM)

struct instate {
    unsigned char phase;        /* 0 directory entry, 1 header, 2 VLIR record block, 3 data, 4 done */
    unsigned pos;               /* bytes into this part */
    unsigned char entry[254], header[254], recs[254], idx[254];
    unsigned char vlir;
    unsigned char rec;          /* VLIR: the record arriving */
    unsigned recLen, recValid;  /* its bytes in the file and the ones that count */
    unsigned nblocks;
    unsigned char err;
    /* the chain being written */
    unsigned char blk[256];
    unsigned char used;         /* bytes in blk after the link */
    unsigned char have, full;
    struct tr_se cur, first, next;
};
/* $6000-$7FFF: data (the list of programs, $6000-$77FF), in (the install state, $7800-$7D0C), the programs'
   fields (ptab, $7D0D-$7EEC), piece (the download, a piece at a time, $7F00-$7FFF) */
#define in (*(struct instate *)(FREE_RAM + DATA_SIZE))
#define PKG_RAM (FREE_RAM + DATA_SIZE + sizeof(struct instate))
#define PIECE_OFS 0x1f00
#define piece (FREE_RAM + PIECE_OFS)
typedef char ptab_fits[(DATA_SIZE + sizeof(struct instate) + sizeof(struct pkgtab) <= PIECE_OFS) ? 1 : -1];
#define pfile ptab.file
#define pname ptab.name
#define pclass ptab.cls
#define pcat ptab.cat
#define pdesc ptab.desc
static unsigned pblocks[MAXPKG];
static unsigned char pstate[MAXPKG];       /* 0 not installed, 1 installed, 2 an update is there */
static unsigned char npkg;
static char url[160];
static char row[90];
static char *f[7];

static void menuInfo(void);
static void menuInstall(void);
static void menuDelete(void);
static void menuRefresh(void);
static void menuQuit(void);
static void menuServer(void);
static void __fastcall__ menuDrive(unsigned char n);   /* GEOS passes the item in A */

/* the drives: home is the one the Store runs from (FujiNet Prefs there, and DESK TOP to go back to), target the
   one it installs on and looks at (drive A or B, options -> install on; prefs.store) */
static unsigned char home, target;
static char driveLabel[2][24], targetName[17];

static struct menu geosMenu = {
    { 0, 0, 0, 0 }, 1 | VERTICAL,
    { { "GEOS Store info", MENU_ACTION, menuInfo } }
};

static struct menu fileMenu = {
    { 0, 0, 0, 0 }, 4 | VERTICAL,
    {
        { "install / update", MENU_ACTION, menuInstall },
        { "delete", MENU_ACTION, menuDelete },
        { "refresh", MENU_ACTION, menuRefresh },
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

static struct menu optionsMenu = {            /* "install on" only with a drive B */
    { 0, 0, 0, 0 }, 2 | VERTICAL,
    {
        { "server...", MENU_ACTION, menuServer },
        { "install on", SUB_MENU, &driveMenu },
    }
};

static struct menu mainMenu = {
    { 0, UI_MENU_H - 1, 0, 0 }, 3 | HORIZONTAL,
    {
        { "geos", SUB_MENU, &geosMenu },
        { "file", SUB_MENU, &fileMenu },
        { "options", SUB_MENU, &optionsMenu },
    }
};

static unsigned char split(char *s, unsigned char max)
{
    unsigned char n = 0;
    f[n++] = s;
    for (; *s && n < max; ++s)
        if (*s == '|') {
            *s = 0;
            f[n++] = s + 1;
        }
    return n;
}

static const char *pkgItem(unsigned char n)
{
    return pname[n];
}

/* the columns, from the list's left: "Installed", a box under it (filled: on the disk), name, category, size
   (right aligned at COL_SIZE) and "update" when the server has another version */
#define COL_NAME 50
#define COL_CAT 146
#define COL_SIZE 250
#define COL_STATE 258
static const char installedHead[] = "Installed";
static unsigned char boxX;              /* the box, under the middle of "Installed" */

static struct window box;

static void boxAt(unsigned char top, unsigned left, unsigned char filled)
{
    box.top = top;
    box.bot = top + 6;
    box.left = left;
    box.right = left + 6;
    InitDrawWindow(&box);
    FrameRectangle(0xff);
    if (filled) {
        box.top += 2;
        box.bot -= 2;
        box.left += 2;
        box.right -= 2;
        InitDrawWindow(&box);
        SetPattern(1);
        Rectangle();
    }
}

static void pkgRow(unsigned char n, unsigned char y, unsigned left, unsigned right)
{
    boxAt(y - 6, left + boxX, pstate[n] != 0);
    ui_text_fit(pname[n], y, left + COL_NAME, COL_CAT - COL_NAME - 4);
    ui_text_fit(pcat[n], y, left + COL_CAT, COL_SIZE - COL_CAT - 28);
    sprintf(row, "%uK", (pblocks[n] + 3) / 4);
    ui_text_fit(row, y, left + COL_SIZE - ui_width(row), 28);
    if (pstate[n] == 2)
        ui_text_fit("update", y, left + COL_STATE, right - left - COL_STATE);
}

/* the columns' names over the list, and a line under them */
static void header(void)
{
    unsigned left = listArea.left + 2;
    unsigned char y = listArea.top - 4;
    boxX = (ui_width(installedHead) - 7) / 2;
    ui_text_fit(installedHead, y, left, COL_NAME - 4);
    ui_text_fit("Name", y, left + COL_NAME, 60);
    ui_text_fit("Category", y, left + COL_CAT, 60);
    ui_text_fit("Size", y, left + COL_SIZE - ui_width("Size"), 30);
    HorizontalLine(0xff, listArea.top - 2, listArea.left, listArea.right);
}

/* is it on the disk, and the same version? */
static unsigned char installed(unsigned char n)
{
    if (FindFile(pname[n]))
        return 0;
    if (GetFHdrInfo(&dirEntryBuf))
        return 1;
    return strncmp(fileHeader.class_name, pclass[n], 18) ? 2 : 1;
}

/* drive 8 or 9 current and its disk open; 0 if it's there */
static unsigned char useDrive(unsigned char d)
{
    if (curDrive != d)
        SetDevice(d);
    return OpenDisk();
}

static unsigned char hasDriveB(void)
{
    return *(unsigned char *)0x848f != 0;     /* driveType for drive 9 (cc65's driveType can't be indexed) */
}

/* the drive menu's items: the drives' disk names, the target marked; on the target drive afterwards */
static void labels(void)
{
    static char nm[20];
    unsigned char i, j;
    for (i = 0; i < 2; ++i) {
        if (i && !hasDriveB()) {
            strcpy(driveLabel[1], " drive B: none");
            continue;
        }
        /* OpenDisk keeps the name in DrACurDkNm / DrBCurDkNm ($841e, $8430, padded with $a0); not cc65's
           GetPtrCurDkNm: it takes the X the Kernal leaves for an error and returns nothing */
        nm[0] = 0;
        if (!useDrive(8 + i))
            memcpy(nm, (char *)(i ? 0x8430 : 0x841e), 16);
        for (j = 0; j < 16 && (unsigned char)nm[j] != 0xa0 && nm[j]; ++j)
            ;
        nm[j] = 0;                      /* the name's padding off */
        sprintf(driveLabel[i], "%cdrive %c: %s", 8 + i == target ? '*' : ' ', 'A' + i, nm);
        if (8 + i == target)
            strcpy(targetName, nm);
    }
    optionsMenu.number = (hasDriveB() ? 2 : 1) | VERTICAL;
    ui_menu_layout(&mainMenu);
    useDrive(target);
}

/* FujiNet Prefs are on the home drive */
static void savePrefs(void)
{
    useDrive(home);
    prefs_save();
    useDrive(target);
}

static void title(void)
{
    static char t[48];
    GetDirHead();
    sprintf(t, "GEOS Store - %s, %uK free", targetName, CalcBlksFree() / 4);
    ui_window(&win, t);
}

static void showList(void)
{
    title();
    header();
    ui_list_draw(&pkgs);
    ui_status(&win, npkg ? "Double click a program to install it" : "");
}

static void load(void)
{
    char *p, *nl;
    unsigned char i;

    npkg = 0;
    pkgs.count = 0;
    pkgs.top = 0;
    pkgs.sel = 0xff;
    title();
    ui_status(&win, "Getting the list of programs...");
    sprintf(url, "%s/v1/index?platform=" FN_PLATFORM, prefs.server);
    if (http_get(url, data, DATA_SIZE) < 0) {
        ui_status(&win, "");
        ui_error("Can't get the programs. Is WiFi set up?");
        return;
    }
    for (p = data; p && *p; p = nl) {
        nl = strchr(p, '\n');
        if (nl)
            *nl++ = 0;
        if (!strncmp(p, "PKG|", 4) && npkg < MAXPKG && split(p, 7) == 7) {
            pfile[npkg] = f[1];
            pname[npkg] = f[2];
            pclass[npkg] = f[3];
            pblocks[npkg] = atoi(f[4]);
            pcat[npkg] = f[5];
            pdesc[npkg++] = f[6];
        }
    }
    ui_status(&win, "Looking at the disk...");
    for (i = 0; i < npkg; ++i)
        pstate[i] = installed(i);
    pkgs.count = npkg;
    showList();
}

/* --- writing a convert file to the disk as it arrives --- */


static void writeBlk(void)
{
    if (!in.err)
        in.err = PutBlock(&in.cur, (char *)in.blk);
}

static void alloc(struct tr_se *ts)
{
    *ts = in.cur;
    if (!in.err) {
        in.err = disk_alloc(ts);
        ++in.nblocks;
    }
}

static void chainStart(void)
{
    in.have = 0;
    in.full = 0;
}

static void chainByte(unsigned char b)
{
    if (in.full) {      /* the block is full and there's more: on to a new one */
        alloc(&in.next);
        in.blk[0] = in.next.track;
        in.blk[1] = in.next.sector;
        writeBlk();
        in.cur = in.next;
        in.used = 0;
        in.full = 0;
    }
    if (!in.have) {
        alloc(&in.cur);
        in.first = in.cur;
        in.have = 1;
        in.used = 0;
    }
    in.blk[2 + in.used++] = b;
    if (in.used == 254)
        in.full = 1;
}

/* the chain's last block: (0, index of its last byte), lastByte 0: as many as there are */
static void chainEnd(unsigned char lastByte)
{
    if (!in.have) {
        /* no data: one empty block */
        alloc(&in.cur);
        in.first = in.cur;
        in.used = 0;
    }
    in.blk[0] = 0;
    in.blk[1] = lastByte ? lastByte : in.used + 1;
    writeBlk();
}

static void nextRecord(void)
{
    /* records without data keep their entry (0,0 or 0,$ff) */
    while (in.rec < 127 && in.recs[2 * in.rec] == 0) {
        in.idx[2 * in.rec] = 0;
        in.idx[2 * in.rec + 1] = in.recs[2 * in.rec + 1];
        ++in.rec;
    }
    if (in.rec >= 127) {
        in.phase = 4;
        return;
    }
    in.recLen = in.recs[2 * in.rec] * 254u;
    in.recValid = in.recLen - 254u + in.recs[2 * in.rec + 1] - 1u;
    in.pos = 0;
    chainStart();
}

static unsigned long got;
static unsigned long total;

static unsigned char received(char *d, unsigned len, void *ctx)
{
    unsigned i;
    unsigned char b;
    (void)ctx;

    got += len;
    for (i = 0; i < len && !in.err; ++i) {
        b = d[i];
        switch (in.phase) {
        case 0:
            in.entry[in.pos++] = b;
            if (in.pos == 254) {
                if (memcmp(in.entry + 33, " formatted GEOS file", 20)) {
                    in.err = 0xfe;      /* not a convert file */
                    return 0;
                }
                in.vlir = in.entry[21] == 1;
                in.phase = 1;
                in.pos = 0;
            }
            break;
        case 1:
            in.header[in.pos++] = b;
            if (in.pos == 254) {
                in.pos = 0;
                in.phase = in.vlir ? 2 : 3;
                chainStart();
            }
            break;
        case 2:
            in.recs[in.pos++] = b;
            if (in.pos == 254) {
                in.rec = 0;
                in.phase = 3;
                nextRecord();
            }
            break;
        case 3:
            if (!in.vlir) {
                chainByte(b);
                break;
            }
            if (in.pos < in.recValid)
                chainByte(b);
            if (++in.pos == in.recLen) {
                chainEnd(in.recs[2 * in.rec + 1]);
                in.idx[2 * in.rec] = in.first.track;
                in.idx[2 * in.rec + 1] = in.first.sector;
                ++in.rec;
                nextRecord();
            }
            break;
        }
    }
    sprintf(row, "Installing... %luK of %luK", got / 1024, total / 1024);
    ui_status(&win, row);
    return !in.err;
}

static unsigned char finish(void)
{
    unsigned char off;
    struct tr_se hdrTs, dataTs;

    if (in.phase < 3)
        return 0xfe;
    if (!in.vlir) {
        chainEnd(0);
    } else if (in.phase == 3) {
        /* a convert file may end with its last record's last block cut after the bytes that count */
        if (in.pos < in.recValid)
            return 0xfe;        /* cut short */
        chainEnd(in.recs[2 * in.rec + 1]);
        in.idx[2 * in.rec] = in.first.track;
        in.idx[2 * in.rec + 1] = in.first.sector;
        ++in.rec;
        nextRecord();
        if (in.phase != 4)
            return 0xfe;        /* records missing */
    }
    dataTs = in.first;
    /* header block */
    alloc(&hdrTs);
    in.blk[0] = 0;
    in.blk[1] = 0xff;
    memcpy(in.blk + 2, in.header, 254);
    in.cur = hdrTs;
    writeBlk();
    if (in.vlir) {
        while (in.rec < 127) {         /* records not in the file */
            in.idx[2 * in.rec] = 0;
            in.idx[2 * in.rec + 1] = 0;
            ++in.rec;
        }
        alloc(&dataTs);
        in.blk[0] = 0;
        in.blk[1] = 0xff;
        memcpy(in.blk + 2, in.idx, 254);
        in.cur = dataTs;
        writeBlk();
    }
    if (in.err)
        return in.err;
    /* directory entry: the convert file's, with this disk's blocks */
    in.entry[1] = dataTs.track;
    in.entry[2] = dataTs.sector;
    in.entry[19] = hdrTs.track;
    in.entry[20] = hdrTs.sector;
    in.entry[28] = in.nblocks & 0xff;
    in.entry[29] = in.nblocks >> 8;
    off = disk_free_slot();
    if (!off)
        return FULL_DIRECTORY;
    memcpy((char *)0x8000 + off, in.entry, 30);     /* diskBlkBuf */
    in.err = PutBlock(&disk_slot_ts, (char *)0x8000);
    if (in.err)
        return in.err;
    return PutDirHead();
}

/* files in the directory: DESK TOP shows 18 pages of 8 (as on a 1541) */
#define DESKTOP_FILES 144

static unsigned countFiles(void)
{
    struct tr_se ts;
    unsigned count = 0;
    unsigned char k, blocks = 0;
    char *blk = piece;

    GetDirHead();
    ts.track = ((char *)0x8200)[0];       /* curDirHead */
    ts.sector = ((char *)0x8200)[1];
    while (ts.track && ++blocks < 128) {
        if (GetBlock(&ts, blk))
            break;
        for (k = 0; k < 8; ++k)
            if (blk[2 + k * 32])
                ++count;
        ts.track = blk[0];
        ts.sector = blk[1];
    }
    return count;
}

static void install(unsigned char n)
{
    static char q[60];
    unsigned char err;

    if (pstate[n] == 2) {
        if (DlgBoxYesNo("Update this program?", pname[n]) != YES)
            return;
        DeleteFile(pname[n]);
    } else if (pstate[n] == 1) {
        if (DlgBoxYesNo("It's installed. Install it again?", pname[n]) != YES)
            return;
        DeleteFile(pname[n]);
    } else {
        sprintf(q, "%s, %uK?", pname[n], (pblocks[n] + 3) / 4);
        if (DlgBoxYesNo("Install this program:", q) != YES)
            return;
    }
    if (pstate[n] == 0 && countFiles() >= DESKTOP_FILES - 1) {
        if (DlgBoxOkCancel("DESK TOP shows 144 files at most.", "Install it anyway?") != OK)
            return;
    }
    GetDirHead();
    if (CalcBlksFree() < pblocks[n] + 4) {
        ui_message("There's no room for it on the disk.", pname[n]);
        return;
    }
    memset(&in, 0, sizeof(in));
    got = 0;
    total = pblocks[n] * 254ul + 254;
    url_encode(q, pfile[n], sizeof(q));
    sprintf(url, "%s/v1/pkg/%s?platform=" FN_PLATFORM, prefs.server, q);
    ui_status(&win, "Installing...");
    if (http_stream(url, piece, 256, received, 0) < 0 || in.err) {
        err = in.err;
        GetDirHead();       /* forget the blocks */
        showList();
        if (err == 0xfe)
            ui_message("That isn't a GEOS program.", pname[n]);
        else if (err)
            ui_message("The disk had an error.", "Nothing was installed.");
        else
            ui_error("The download failed, nothing was installed.");
        return;
    }
    err = finish();
    if (err) {
        GetDirHead();
        showList();
        ui_message(err == FULL_DIRECTORY ? "The directory is full." :
                   err == 0xfe ? "The download was incomplete." : "The disk had an error.",
                   err != 0xfe && target == 9 ? "Is drive B read-only? Nothing was installed." :
                   "Nothing was installed.");
        return;
    }
    pstate[n] = installed(n);
    showList();
    ui_message("Installed:", pname[n]);
}

static void picked(unsigned char n)
{
    if (n != 0xff)
        ui_status(&win, pdesc[n]);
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
    ui_list_click(&pkgs);
}

static void keyPress(void)
{
    ui_list_key(&pkgs, keyData);
}

static void menuInfo(void)
{
    GotoFirstMenu();
    ui_about("GEOS Store " VERSION, "Programs for GEOS, through FujiNet");
}

static void menuInstall(void)
{
    GotoFirstMenu();
    if (pkgs.sel == 0xff)
        ui_message("Pick a program in the list first.", "");
    else
        install(pkgs.sel);
}

static void menuDelete(void)
{
    unsigned char n = pkgs.sel;
    GotoFirstMenu();
    if (n == 0xff || !pstate[n]) {
        ui_message("Pick an installed program first.", "");
        return;
    }
    if (DlgBoxYesNo("Delete this program?", pname[n]) != YES)
        return;
    if (DeleteFile(pname[n]))
        ui_message("Couldn't delete it.", pname[n]);
    pstate[n] = installed(n);
    showList();
}

static void menuRefresh(void)
{
    GotoFirstMenu();
    load();
}

static void menuQuit(void)
{
    useDrive(home);                     /* DESK TOP is there */
    EnterDeskTop();
}

static void __fastcall__ menuDrive(unsigned char n)
{
    unsigned char i;
    GotoFirstMenu();
    if (n && !hasDriveB()) {
        ui_message("There's no drive B.", "Mount a GEOS disk in D2: and restart the Store.");
        return;
    }
    target = 8 + n;
    if (useDrive(target)) {
        ui_message("Can't open the disk in that drive.", "");
        target = home;
    }
    strcpy(prefs.store, target == 9 ? "b" : "a");
    savePrefs();
    labels();
    for (i = 0; i < npkg; ++i)
        pstate[i] = installed(i);
    pkgs.sel = 0xff;
    showList();
}

static void menuServer(void)
{
    static char s[48];
    GotoFirstMenu();
    strcpy(s, prefs.server);
    if (ui_ask("Server (N:HTTPS://host):", s, sizeof(s) - 1) && s[0]) {
        strcpy(prefs.server, s);
        savePrefs();
        load();
    }
}

void main(void)
{
    ui_background();
    home = target = curDrive;
    prefs_load();
    if (prefs.store[0] == 'b' && hasDriveB())
        target = 9;
    else if (prefs.store[0] == 'a')
        target = 8;
    labels();
    ui_menu(&mainMenu);
    if (!fn_present()) {
        fn_error = FN_NODRIVER;
        ui_error("GEOS Store talks to FujiNet through");
        EnterDeskTop();
    }
    listArea.top = win.top + 27;      /* under the columns' names (header) */
    listArea.bot = win.bot - 14;
    listArea.left = win.left + 4;
    listArea.right = win.right - 4;
    ui_list_init(&pkgs, &listArea);
    pkgs.item = pkgItem;
    pkgs.draw = pkgRow;
    pkgs.picked = picked;
    pkgs.opened = opened;
    otherPressVec = otherPress;
    keyVector = keyPress;
    load();
    MainLoop();
}
