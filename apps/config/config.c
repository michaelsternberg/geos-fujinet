/*
 * FujiNet Config for GEOS: FujiNet's host and drive slots, as FujiNet's CONFIG shows them (fujinet-config's
 * hosts_and_devices.c, select_file.c, select_slot.c), with GEOS's menus and the mouse, or the keyboard
 *
 * The slots: the 8 hosts (open, edit, clear) and the 8 drives (eject, read only or read/write).
 * The mouse as in DeskTop: a click selects a row, a double click opens a host, a click on the selected host (not
 * followed by a second one) edits its name.
 * A host's files: its folders and disk images, a double click opens a folder or picks an image; then a dialog box
 * with the drives D2:-D8:, for the one to mount it in, and a "Writable" checkbox; mounted, back to the slots.
 * D1: holds GEOS's own disk while GEOS runs: it is locked, and so is its host.
 * D2: is GEOS's drive B when it holds a big GEOS disk: GEOS looks at it again when a program quits.
 *
 * FujiNet ($70): $F4/$F3 host slots, $F2 drive slots (304 bytes: SIO call version 4), $DA a drive's path,
 * $E2 set it, $F9 mount a host, $F8 mount an image, $E9 unmount; $F7 open a directory, $F6 read an entry, $E4
 * seek, $F5 close it (common/slots.c).
 */

#include <geos.h>
#include <string.h>
#include "fujinet.h"
#include "ui.h"

#define VERSION "1.0"

static char hosts[FN_HOSTS][FN_HOST_LEN];
static fn_drive drives[FN_DRIVES];
static char path[FN_PATH_LEN];
static char edit[FN_HOST_LEN];
static char line[48];
static char resp[48];       /* a directory entry */

/* a host's files: the folder's entries in FREE_RAM, a ".." row first below the host's top folder */
typedef struct {
    char name[34];          /* (a long one cut short with "...") */
    unsigned char flags;
} entry;
#define E_DIR       1
#define E_TRUNC     2
#define ENTRY_READ  (FN_DIR_DETAILS_LEN + sizeof(((entry *)0)->name))
#define MAX_ENTRIES 200     /* (FREE_RAM_SIZE / sizeof(entry) = 204) */
static entry *const entries = (entry *)FREE_RAM;
static unsigned char nEntries, parent, more;
static unsigned char browseHost = 0xff;
static char dir[FN_PATH_LEN] = "/";     /* the folder: "/", "/games/" */
static char filter[24];

#define VIEW_SLOTS  0
#define VIEW_FILES  1
static unsigned char view;

/* the window: two lists of 8 rows, each under a title bar */
static struct window win = { 16, 198, 4, 315 };
#define HOSTS_TOP   27      /* (title bar 17-25, line 26) */
#define DRIVES_TOP  118     /* (line 107, title bar 108-116, line 117) */
static struct window hostArea = { HOSTS_TOP, HOSTS_TOP + 79, 5, 314 };
static struct window driveArea = { DRIVES_TOP, DRIVES_TOP + 79, 5, 314 };
static ui_list hostList, driveList, fileList;
#define FILES_TOP   39      /* (title bar 17-25, line 26, the folder 27-37, line 38) */
static struct window fileArea = { FILES_TOP, 197, 5, 314 };
static ui_list *focus = &hostList;

static void menuInfo(void);
static void menuRefresh(void);
static void menuQuit(void);
static void menuOpen(void);
static void menuEdit(void);
static void menuClear(void);
static void menuEject(void);
static void menuReadOnly(void);
static void menuReadWrite(void);
static void menuClose(void);
static void menuOpenFile(void);
static void menuUp(void);
static void menuFilter(void);
static void menuRefreshFiles(void);
static void menuKeys(void);

static struct menu geosMenu = {
    { 0, 0, 0, 0 }, 1 | VERTICAL,
    { { "FujiNet Config info", MENU_ACTION, menuInfo } }
};

static struct menu fileMenu = {
    { 0, 0, 0, 0 }, 2 | VERTICAL,
    {
        { "refresh", MENU_ACTION, menuRefresh },
        { "quit", MENU_ACTION, menuQuit },
    }
};

static struct menu hostMenu = {
    { 0, 0, 0, 0 }, 3 | VERTICAL,
    {
        { "open   RETURN", MENU_ACTION, menuOpen },
        { "edit...   E", MENU_ACTION, menuEdit },
        { "clear   DEL", MENU_ACTION, menuClear },
    }
};

static struct menu driveMenu = {
    { 0, 0, 0, 0 }, 3 | VERTICAL,
    {
        { "eject   E", MENU_ACTION, menuEject },
        { "read only   R", MENU_ACTION, menuReadOnly },
        { "read/write   W", MENU_ACTION, menuReadWrite },
    }
};

static struct menu helpMenu = {
    { 0, 0, 0, 0 }, 1 | VERTICAL,
    { { "keys", MENU_ACTION, menuKeys } }
};

static struct menu mainMenu = {
    { 0, UI_MENU_H - 1, 0, 0 }, 5 | HORIZONTAL,
    {
        { "geos", SUB_MENU, &geosMenu },
        { "file", SUB_MENU, &fileMenu },
        { "host", SUB_MENU, &hostMenu },
        { "drive", SUB_MENU, &driveMenu },
        { "help", SUB_MENU, &helpMenu },
    }
};

/* the files' menus */
static struct menu filesFileMenu = {
    { 0, 0, 0, 0 }, 3 | VERTICAL,
    {
        { "close   ESC", MENU_ACTION, menuClose },
        { "refresh", MENU_ACTION, menuRefreshFiles },
        { "quit", MENU_ACTION, menuQuit },
    }
};

static struct menu folderMenu = {
    { 0, 0, 0, 0 }, 3 | VERTICAL,
    {
        { "open   RETURN", MENU_ACTION, menuOpenFile },
        { "up   DEL", MENU_ACTION, menuUp },
        { "filter...   F", MENU_ACTION, menuFilter },
    }
};

static struct menu filesMenu = {
    { 0, UI_MENU_H - 1, 0, 0 }, 4 | HORIZONTAL,
    {
        { "geos", SUB_MENU, &geosMenu },
        { "file", SUB_MENU, &filesFileMenu },
        { "folder", SUB_MENU, &folderMenu },
        { "help", SUB_MENU, &helpMenu },
    }
};

/* the help menu's keys */
#define KX 12               /* the keys' column, and their meaning's */
#define MX 96
#define LN(n) (14 + 10 * (n))

static const dlgBoxStr keysBox = {
    DB_SETPOS(1, 8, 191, 16, 303),       /* (its shadow 8 lines below: on the screen, 200 lines) */
    DB_TXTSTR(KX, LN(0), CBOLDON "Host and drive slots"),
    DB_TXTSTR(KX, LN(1), CPLAINTEXT "up, down (- =)"),
    DB_TXTSTR(MX, LN(1), "choose;  on past the hosts to the drives"),
    DB_TXTSTR(KX, LN(2), "TAB"),
    DB_TXTSTR(MX, LN(2), "from the hosts to the drives, and back"),
    DB_TXTSTR(KX, LN(3), "RETURN"),
    DB_TXTSTR(MX, LN(3), "the host's files (or a double click)"),
    DB_TXTSTR(KX, LN(4), "E;  DEL, D"),
    DB_TXTSTR(MX, LN(4), "edit the host's name;  clear it"),
    DB_TXTSTR(KX, LN(5), "E;  R;  W"),
    DB_TXTSTR(MX, LN(5), "a drive: eject;  read only;  read/write"),
    DB_TXTSTR(KX, LN(6) + 3, CBOLDON "A host's files"),
    DB_TXTSTR(KX, LN(7) + 3, CPLAINTEXT "up, down (- =)"),
    DB_TXTSTR(MX, LN(7) + 3, "choose"),
    DB_TXTSTR(KX, LN(8) + 3, "RETURN"),
    DB_TXTSTR(MX, LN(8) + 3, "open a folder;  a disk: mount it"),
    DB_TXTSTR(KX, LN(9) + 3, "DEL;  ESC"),
    DB_TXTSTR(MX, LN(9) + 3, "up a folder;  back to the slots"),
    DB_TXTSTR(KX, LN(10) + 3, "F"),
    DB_TXTSTR(MX, LN(10) + 3, "only the names that match (*.atr)"),
    DB_TXTSTR(KX, LN(11) + 6, CBOLDON "Mounting a disk"),
    DB_TXTSTR(KX, LN(12) + 6, CPLAINTEXT "up, down;  W"),
    DB_TXTSTR(MX, LN(12) + 6, "the drive;  writable or not"),
    DB_TXTSTR(KX, LN(13) + 6, "RETURN;  ESC"),
    DB_TXTSTR(MX, LN(13) + 6, "mount it there;  cancel"),
    DB_TXTSTR(KX, LN(14) + 9, "A click on the chosen host edits it."),  /* (left of OK) */
    DB_ICON(OK, 28, 166),
    DB_END
};

static void menuKeys(void)
{
    GotoFirstMenu();
    DoDlgBox(&keysBox);
}

/* a menu bar for the view, the other one's gone */
static void setMenu(struct menu *m)
{
    SetPattern(0);
    ui_rect(0, UI_MENU_H, 0, 319);
    Rectangle();
    ui_menu(m);
}

/* a title bar as a DeskTop window's, across the window at y (9 rows) with a line below */
static void titleBar(unsigned char y, const char *title)
{
    unsigned width = ui_width(title) + strlen(title) + 16;     /* bold: a pixel more per character */
    unsigned mid = (win.left + win.right) / 2;

    SetPattern(0);
    ui_rect(y, y + 8, win.left + 1, win.right - 1);
    Rectangle();
    SetPattern(9);
    ui_rect(y + 1, y + 7, win.left + 2, win.right - 2);
    Rectangle();
    SetPattern(0);
    ui_rect(y + 1, y + 7, mid - width / 2, mid + width / 2);
    Rectangle();
    HorizontalLine(0xff, y + 9, win.left, win.right);
    PutString(CBOLDON, 0, 0);
    ui_text(title, y + 7, mid - width / 2 + 8);
    PutString(CPLAINTEXT, 0, 0);
}

static unsigned char isEmpty(unsigned char d)
{
    return drives[d].host == FN_NO_HOST || !drives[d].file[0];
}

/* the host GEOS's disk is on (D1:'s), or FN_NO_HOST */
static unsigned char geosHost(void)
{
    return isEmpty(0) ? FN_NO_HOST : drives[0].host;
}

static void drawHost(unsigned char n, unsigned char y, unsigned left, unsigned right)
{
    line[0] = '1' + n;
    line[1] = 0;
    ui_text(line, y, left + 2);
    if (hosts[n][0])
        ui_text_fit(hosts[n], y, left + 16, right - left - 70);
    else
        ui_text("Empty", y, left + 16);
    if (n == geosHost())
        ui_text("GEOS disk", y, right - ui_width("GEOS disk"));
}

static void drawDrive(unsigned char n, unsigned char y, unsigned left, unsigned right)
{
    line[0] = 'D';
    line[1] = '1' + n;
    line[2] = ':';
    line[3] = 0;
    ui_text(line, y, left + 2);
    if (isEmpty(n)) {
        ui_text("Empty", y, left + 40);
    } else {
        ui_text(drives[n].mode & FN_MODE_WRITE ? "W" : "R", y, left + 26);
        ui_text_fit(drives[n].file, y, left + 40, right - left - 100);
        line[0] = 'H';
        line[1] = '1' + drives[n].host;
        line[2] = 0;
        ui_text(line, y, right - 56);
    }
    if (n == 0)
        ui_text("locked", y, right - ui_width("locked"));
    else if (n == 1 && !isEmpty(1))
        ui_text("B", y, right - ui_width("B"));
}

static void clearWindow(void)
{
    SetPattern(0);
    ui_rect(win.top, win.bot, win.left, win.right);
    Rectangle();
    FrameRectangle(0xff);
}

static void drawAll(void)
{
    clearWindow();
    titleBar(win.top + 1, "Host Slots");
    HorizontalLine(0xff, DRIVES_TOP - 11, win.left, win.right);
    titleBar(DRIVES_TOP - 10, "Drive Slots");
    ui_list_draw(&hostList);
    ui_list_draw(&driveList);
}

/* read the slots again; returns 0 if FujiNet didn't answer */
static unsigned char load(void)
{
    if (fn_get_hosts(hosts) != FN_OK || fn_get_drives(drives) != FN_OK) {
        ui_error("Can't read FujiNet's slots.");
        return 0;
    }
    return 1;
}

static void reload(void)
{
    load();
    if (view == VIEW_SLOTS) {
        ui_list_draw(&hostList);
        ui_list_draw(&driveList);
    }
}

/* the list with the selection: the other one's selection goes */
static void setFocus(ui_list *l)
{
    ui_list *other = l == &hostList ? &driveList : &hostList;

    focus = l;
    if (other->sel != 0xff) {
        other->sel = 0xff;
        ui_list_draw(other);
    }
}

static void hostPicked(unsigned char n)
{
    if (n != 0xff)
        setFocus(&hostList);
}

static void drivePicked(unsigned char n)
{
    if (n != 0xff)
        setFocus(&driveList);
}

/* hosts */

static unsigned char hostLocked(unsigned char h)
{
    if (h != geosHost())
        return 0;
    ui_message("GEOS's disk (D1:) is on this host:", "it can't change while GEOS runs.");
    return 1;
}

/* give host h a new name: the drives on it are ejected (FujiNet would let them go anyway) */
static void setHost(unsigned char h, const char *name)
{
    unsigned char d, b = 0;

    for (d = FN_DRIVES; d-- > 1; )
        if (!isEmpty(d) && drives[d].host == h) {
            fn_eject(d);
            if (d == 1)
                b = 1;
        }
    if (h == browseHost)        /* (its files are gone) */
        browseHost = 0xff;
    strcpy(hosts[h], name);
    if (fn_put_hosts(hosts) != FN_OK)
        ui_error("Can't change the host.");
    reload();
    if (b)
        ui_message("Drive B (D2:) was on this host:", "it was ejected.");
}

static void editHost(unsigned char h)
{
    if (hostLocked(h))
        return;
    strcpy(edit, hosts[h]);
    if (!ui_ask(CBOLDON "Host name" CPLAINTEXT " (SD, or a TNFS server):", edit, FN_HOST_LEN - 1))
        return;
    if (strcmp(edit, hosts[h]))
        setHost(h, edit);
}

static void showFiles(void);
static void showSlots(void);
static void pick(ui_list *l, unsigned char n);

/* host h's files: its top folder, or the folder left last time on the same host */
static void openHost(unsigned char h)
{
    if (!hosts[h][0]) {
        ui_message("This host is empty:", "give it a name first.");
        return;
    }
    if (fn_mount_host(h) != FN_OK) {
        ui_error("Can't connect to the host.");
        return;
    }
    if (h != browseHost) {
        browseHost = h;
        strcpy(dir, "/");
        filter[0] = 0;
    }
    showFiles();
}

static void clearHost(unsigned char h)
{
    if (!hosts[h][0] || hostLocked(h))
        return;
    if (DlgBoxYesNo("Clear this host?", hosts[h]) == YES)
        setHost(h, "");
}

/* drives */

static unsigned char driveLocked(unsigned char d)
{
    if (d != 0)
        return 0;
    ui_message("D1: holds GEOS's own disk:", "it can't change while GEOS runs.");
    return 1;
}

/* (once) */
static void driveB(unsigned char d)
{
    static unsigned char told;

    if (d == 1 && !told) {
        told = 1;
        ui_message("GEOS looks at D2: (drive B) again", "when this program quits.");
    }
}

static void eject(unsigned char d)
{
    if (driveLocked(d) || isEmpty(d))
        return;
    if (fn_eject(d) != FN_OK)
        ui_error("Can't eject the disk.");
    reload();
    driveB(d);
}

/* put the image `path` (on host h) in drive d, empty, and mount it; read/write falls back to read only.
   Returns the mode it's mounted in, 0 if it isn't */
static unsigned char mountPath(unsigned char d, unsigned char h, unsigned char mode)
{
    fn_set_drive(d, h, mode, path);
    fn_mount_host(h);
    if (fn_mount_drive(d, mode) != FN_OK) {
        if (mode == FN_MODE_WRITE) {
            /* (a read only image, or host) */
            fn_set_drive(d, h, FN_MODE_READ, path);
            if (fn_mount_drive(d, FN_MODE_READ) == FN_OK) {
                reload();
                ui_message("The disk can't be written to:", "it's mounted read only.");
                driveB(d);
                return FN_MODE_READ;
            }
        }
        fn_eject(d);
        reload();
        ui_error("Can't mount the disk.");
        return 0;
    }
    reload();
    driveB(d);
    return mode;
}

/* mount drive d's image again, read only or read/write (as CONFIG's hosts_and_devices_devices_set_mode) */
static void setMode(unsigned char d, unsigned char mode)
{
    if (driveLocked(d) || isEmpty(d) || (drives[d].mode & 3) == mode)
        return;
    if (fn_drive_path(d, path) != FN_OK || !path[0]) {
        ui_error("Can't read the drive's disk.");
        return;
    }
    fn_eject(d);
    mountPath(d, drives[d].host, mode);
}

/* the drive dialog: an image picked in the files, the drive for it (D2:-D8:) and whether it's writable */

#define DD_TOP      28
#define DD_LEFT     40
#define DD_LIST     (DD_TOP + 20)       /* 7 rows */
#define DD_BOX      (DD_TOP + 98)       /* the checkbox, "Writable" right of it */
static struct window ddArea = { DD_LIST, DD_LIST + 69, DD_LEFT + 8, DD_LEFT + 231 };
static ui_list ddList;
static unsigned char ddWrite, ddDone;
static const char *ddName;
static void ddDraw(void);
static void ddClick(void);
static void ddKey(void);

static const dlgBoxStr ddDialog = {
    DB_SETPOS(1, DD_TOP, DD_TOP + 139, DD_LEFT, DD_LEFT + 239),
    DB_USRROUT(ddDraw),
    DB_OPVEC(ddClick),
    DB_ICON(OK, 1, 116),
    DB_ICON(CANCEL, 23, 116),
    DB_END
};

static void ddRow(unsigned char n, unsigned char y, unsigned left, unsigned right)
{
    drawDrive(n + 1, y, left, right);
}

static void ddOpened(unsigned char n)
{
    (void)n;
    ddDone = 1;             /* (ended in ddClick or ddKey: RstrFrmDialogue doesn't come back) */
}

static void ddBox(void)
{
    ui_checkbox(DD_BOX, DD_LEFT + 8, ddWrite);
}

static void ddDraw(void)
{
    UseSystemFont();
    strcpy(line, CBOLDON "Mount ");
    strncat(line, ddName, 28);
    if (strlen(ddName) > 28)
        strcat(line, "...");
    strcat(line, " in:" CPLAINTEXT);
    ui_text(line, DD_TOP + 13, DD_LEFT + 8);
    ui_rect(DD_LIST - 1, DD_LIST + 70, DD_LEFT + 7, DD_LEFT + 232);
    FrameRectangle(0xff);
    ui_list_draw(&ddList);
    ui_text("Writable (W)", DD_BOX + 6, DD_LEFT + 20);
    ddBox();
    keyVector = ddKey;
}

/* no locals on the C stack in these two: RstrFrmDialogue doesn't come back (common/password.c) */
static void ddClick(void)
{
    if (mouseData & 0x80)
        return;
    if (mouseYPos >= DD_BOX - 1 && mouseYPos <= DD_BOX + 7 && mouseXPos >= DD_LEFT + 7
        && mouseXPos <= DD_LEFT + 20 + ui_width("Writable (W)")) {
        ddWrite ^= 1;
        ddBox();
        return;
    }
    ui_list_click(&ddList);
    if (ddDone) {
        sysDBData = OK;
        RstrFrmDialogue();
    }
}

static char ddK;

static void ddKey(void)
{
    ddK = keyData;
    if (ddK == 'w' || ddK == 'W') {
        ddWrite ^= 1;
        ddBox();
    } else if (ddK == KEY_LARROW) {
        sysDBData = CANCEL;
        RstrFrmDialogue();
    } else {
        ui_list_key(&ddList, ddK);      /* (RETURN: ddOpened) */
        if (ddDone) {
            sysDBData = OK;
            RstrFrmDialogue();
        }
    }
}

/* the drive (1-7) for the image `name`, and in *mode how; 0 if cancelled */
static unsigned char askDrive(const char *name, unsigned char *mode)
{
    unsigned char d, rc;
    void_func keys = keyVector;

    ddName = name;
    ddWrite = ddDone = 0;
    ui_list_init(&ddList, &ddArea);
    ddList.count = FN_DRIVES - 1;
    ddList.draw = ddRow;
    ddList.opened = ddOpened;
    for (d = 1; d < FN_DRIVES - 1 && !isEmpty(d); ++d)
        ;
    ddList.sel = d - 1;                 /* the first empty drive (or D8:) */
    rc = DoDlgBox(&ddDialog);
    keyVector = keys;
    *mode = ddWrite ? FN_MODE_WRITE : FN_MODE_READ;
    return rc == OK && ddList.sel != 0xff ? ddList.sel + 1 : 0;
}

/* image `path` (from the files, its name `name`) into a drive the user picks; returns the drive, 0 if none */
static unsigned char mountImage(const char *name)
{
    unsigned char d, mode;

    load();
    if (!(d = askDrive(name, &mode)))
        return 0;
    if (!isEmpty(d))
        fn_eject(d);
    return mountPath(d, browseHost, mode) ? d : 0;
}

/* the selection's actions */

static unsigned char selected(ui_list *l)
{
    if (focus != l || l->sel == 0xff) {
        ui_message(l == &hostList ? "Pick a host first." : "Pick a drive first.", "");
        return 0xff;
    }
    return l->sel;
}

static void menuOpen(void)
{
    unsigned char h;
    GotoFirstMenu();
    if ((h = selected(&hostList)) != 0xff)
        openHost(h);
}

static void menuEdit(void)
{
    unsigned char h;
    GotoFirstMenu();
    if ((h = selected(&hostList)) != 0xff)
        editHost(h);
}

static void menuClear(void)
{
    unsigned char h;
    GotoFirstMenu();
    if ((h = selected(&hostList)) != 0xff)
        clearHost(h);
}

static void menuEject(void)
{
    unsigned char d;
    GotoFirstMenu();
    if ((d = selected(&driveList)) != 0xff)
        eject(d);
}

static void menuReadOnly(void)
{
    unsigned char d;
    GotoFirstMenu();
    if ((d = selected(&driveList)) != 0xff)
        setMode(d, FN_MODE_READ);
}

static void menuReadWrite(void)
{
    unsigned char d;
    GotoFirstMenu();
    if ((d = selected(&driveList)) != 0xff)
        setMode(d, FN_MODE_WRITE);
}

static void menuInfo(void)
{
    GotoFirstMenu();
    ui_about("FujiNet Config " VERSION, "FujiNet's hosts, drives and disk images");
}

static void menuRefresh(void)
{
    GotoFirstMenu();
    reload();
}

/* the files */

static void drawFile(unsigned char n, unsigned char y, unsigned left, unsigned right)
{
    entry *e;

    if (parent && n == 0) {
        ui_text(".. (up a folder)", y, left + 2);
        return;
    }
    e = &entries[n - parent];
    strcpy(line, e->name);
    if (e->flags & E_DIR)
        strcat(line, "/");
    ui_text_fit(line, y, left + 2, right - left - 4);
}

/* the folder's path, and the filter */
static void drawPath(void)
{
    unsigned w = 0;

    SetPattern(0);
    ui_rect(27, 37, win.left + 1, win.right - 1);
    Rectangle();
    if (filter[0]) {
        strcpy(line, "filter: ");
        strncat(line, filter, sizeof(line) - 9);
        w = ui_width(line) + 8;
        ui_text(line, 35, win.right - w + 4);
    }
    ui_text_fit(dir, 35, win.left + 4, win.right - win.left - 8 - w);
}

/* the open folder's path and filter, as FUJI_OPEN_DIRECTORY takes them */
static unsigned char openDir(void)
{
    memset(path, 0, FN_PATH_LEN);
    strcpy(path, dir);
    strcpy(path + strlen(dir) + 1, filter);
    return fn_open_dir(browseHost, path) == FN_OK;
}

/* the folder's entries (MAX_ENTRIES of them at most); returns 0 if FujiNet couldn't read it */
static unsigned char readDir(void)
{
    entry *e;
    char *name = resp + FN_DIR_DETAILS_LEN;
    unsigned char n;

    nEntries = more = 0;
    parent = dir[1] != 0;
    if (!openDir())
        return 0;
    for (;;) {
        if (fn_read_dir(resp, ENTRY_READ, FN_DIR_DETAILS) != FN_OK) {
            fn_close_dir();
            return 0;
        }
        if (resp[0] == FN_DIR_EOF && resp[1] == FN_DIR_EOF)
            break;
        if (nEntries == MAX_ENTRIES) {
            more = 1;
            break;
        }
        e = &entries[nEntries++];
        resp[ENTRY_READ - 1] = 0;
        n = strlen(name);
        if (n && name[n - 1] == '/')
            name[--n] = 0;
        strcpy(e->name, name);
        e->flags = (resp[FN_DIR_IS_DIR] ? E_DIR : 0) | (resp[FN_DIR_IS_TRUNC] ? E_TRUNC : 0);
    }
    fn_close_dir();
    return 1;
}

/* read the folder and show it, with the folder `back` (the one just left, or "") selected */
static char back[34];

static void loadFiles(void)
{
    unsigned char i;

    fileList.count = 0;
    fileList.top = 0;
    fileList.sel = 0xff;
    drawPath();
    ui_list_draw(&fileList);
    ui_text("Reading the folder...", FILES_TOP + 7, fileArea.left + 4);
    if (!readDir()) {
        ui_list_draw(&fileList);
        ui_error("Can't read the folder.");
        return;
    }
    fileList.count = parent + nEntries;
    for (i = 0; back[0] && i < nEntries; ++i)
        if ((entries[i].flags & E_DIR) && !strcmp(entries[i].name, back)) {
            fileList.sel = parent + i;
            if (fileList.sel >= fileList.rows) {     /* (then count > rows) */
                fileList.top = fileList.sel - fileList.rows / 2;
                if (fileList.top > fileList.count - fileList.rows)
                    fileList.top = fileList.count - fileList.rows;
            }
            break;
        }
    if (fileList.sel == 0xff && fileList.count)
        fileList.sel = 0;
    back[0] = 0;
    ui_list_draw(&fileList);
    if (more)
        ui_message("Only the first 200 are shown:", "folder > filter... shows fewer.");
}

static void showFiles(void)
{
    view = VIEW_FILES;
    setMenu(&filesMenu);
    clearWindow();
    strcpy(line, "Host ");
    line[5] = '1' + browseHost;
    line[6] = ':';
    line[7] = ' ';
    line[8] = 0;
    strcat(line, hosts[browseHost]);
    titleBar(win.top + 1, line);
    HorizontalLine(0xff, FILES_TOP - 1, win.left, win.right);
    loadFiles();
}

static void showSlots(void)
{
    view = VIEW_SLOTS;
    setMenu(&mainMenu);
    load();
    drawAll();
}

/* the entry's whole name (a long one is cut short in the list) after the folder's path, in `path`; returns 0 if
   FujiNet couldn't read it */
static unsigned char fullName(unsigned char i)
{
    unsigned char n = strlen(dir), ok;
    char *name;

    if (!(entries[i].flags & E_TRUNC)) {
        strcpy(path, dir);
        strcat(path, entries[i].name);
        return 1;
    }
    if (!openDir())
        return 0;
    /* (path's the folder's path still, the filter after it) */
    name = path + n;
    ok = fn_dir_seek(i) == FN_OK && fn_read_dir(name, 255 - n, 0) == FN_OK;
    fn_close_dir();
    path[FN_PATH_LEN - 1] = 0;
    n = strlen(path);
    if (n && path[n - 1] == '/')
        path[n - 1] = 0;
    return ok;
}

/* up a folder; from the host's top folder back to the slots */
static void upFolder(void)
{
    char *p;

    if (!dir[1]) {
        showSlots();
        return;
    }
    dir[strlen(dir) - 1] = 0;
    p = strrchr(dir, '/');
    strncpy(back, p + 1, sizeof(back) - 1);
    p[1] = 0;
    loadFiles();
}

/* a folder opened, an image picked for a drive */
static void openFile(unsigned char n)
{
    unsigned char i;

    if (n == 0xff)
        return;
    if (parent && n == 0) {
        upFolder();
        return;
    }
    i = n - parent;
    if (!fullName(i)) {
        ui_error("Can't read the name.");
        return;
    }
    if (strlen(path) > FN_PATH_LEN - 2) {
        ui_message("The path is too long", "for FujiNet.");
        return;
    }
    if (entries[i].flags & E_DIR) {
        strcpy(dir, path);
        strcat(dir, "/");
        loadFiles();
        return;
    }
    /* mounted: the files close, the slots show it */
    if ((i = mountImage(entries[i].name)) != 0) {
        showSlots();
        pick(&driveList, i);
    }
}

static void askFilter(void)
{
    strcpy(edit, filter);
    if (!ui_ask(CBOLDON "Filter" CPLAINTEXT " (*.atr, or empty for all):", edit, sizeof(filter) - 1))
        return;
    strcpy(filter, edit);
    loadFiles();
}

static void menuClose(void)
{
    GotoFirstMenu();
    showSlots();
}

static void menuOpenFile(void)
{
    GotoFirstMenu();
    if (fileList.sel == 0xff)
        ui_message("Pick a file or folder first.", "");
    else
        openFile(fileList.sel);
}

static void menuUp(void)
{
    GotoFirstMenu();
    upFolder();
}

static void menuFilter(void)
{
    GotoFirstMenu();
    askFilter();
}

static void menuRefreshFiles(void)
{
    GotoFirstMenu();
    loadFiles();
}

static void menuQuit(void)
{
    EnterDeskTop();
}

/* mouse and keyboard */

/* a click on the selected host waits for a second one: a double click opens the host, one click alone edits it
   (when the double click time, dblClickCount, has run out: appMain) */
static unsigned char editPending = 0xff;

static void hostOpened(unsigned char n)
{
    editPending = 0xff;
    openHost(n);
}

static void appMainTask(void)
{
    unsigned char h = editPending;

    if (h != 0xff && !dblClickCount && view == VIEW_SLOTS) {
        editPending = 0xff;
        if (hostList.sel == h)
            editHost(h);
    }
}

/* the host last clicked: a click on it again edits it (not on one highlighted at the start, or by the keys) */
static unsigned char clicked = 0xff;

static void otherPress(void)
{
    unsigned char was, wait;

    if (mouseData & 0x80)       /* released */
        return;
    if (view == VIEW_FILES) {
        ui_list_click(&fileList);
        return;
    }
    was = focus == &hostList && hostList.sel == clicked ? clicked : 0xff;
    wait = dblClickCount;
    if (ui_list_click(&hostList)) {
        clicked = hostList.sel;
        /* (the selected row clicked, not as a double click's second click) */
        if (was != 0xff && hostList.sel == was && !wait && editPending == 0xff)
            editPending = was;
        else if (hostList.sel != was)
            editPending = 0xff;
        return;
    }
    editPending = 0xff;
    clicked = 0xff;
    ui_list_click(&driveList);
}

/* row n of list l selected, the other list's selection gone */
static void pick(ui_list *l, unsigned char n)
{
    if (l != &fileList)
        setFocus(l);
    l->sel = n;
    ui_list_draw(l);
}

static void filesKey(char k)
{
    if (k == KEY_LARROW)
        showSlots();
    else if (k == KEY_DELETE)
        upFolder();
    else if (k == 'f' || k == 'F')
        askFilter();
    else if (k == CR && fileList.sel == 0xff && fileList.count)
        pick(&fileList, 0);
    else
        ui_list_key(&fileList, k);
}

static void keyPress(void)
{
    char k = keyData;
    ui_list *l = focus;

    if (k == '-')                       /* (the arrows without CTRL) */
        k = KEY_UP;
    else if (k == '=')
        k = KEY_DOWN;
    if (view == VIEW_FILES) {
        filesKey(k);
        return;
    }
    /* TAB changes lists; up and down go on from one into the other */
    if (k == TAB) {
        pick(l == &hostList ? &driveList : &hostList, 0);
        return;
    }
    if (k == KEY_DOWN && l == &hostList && l->sel == FN_HOSTS - 1) {
        pick(&driveList, 0);
        return;
    }
    if (k == KEY_UP && l == &driveList && l->sel == 0) {
        pick(&hostList, FN_HOSTS - 1);
        return;
    }
    if (k == KEY_UP || k == KEY_DOWN) {
        if (l->sel == 0xff)
            pick(l, 0);
        else
            ui_list_key(l, k);
        return;
    }
    if (l->sel == 0xff)
        return;
    if (l == &hostList) {
        if (k == CR)
            openHost(l->sel);
        else if (k == 'e' || k == 'E')
            editHost(l->sel);
        else if (k == KEY_DELETE || k == 'd' || k == 'D')
            clearHost(l->sel);
    } else {
        if (k == 'e' || k == 'E')
            eject(l->sel);
        else if (k == 'r' || k == 'R')
            setMode(l->sel, FN_MODE_READ);
        else if (k == 'w' || k == 'W')
            setMode(l->sel, FN_MODE_WRITE);
    }
}

void main(void)
{
    ui_background();
    ui_menu(&mainMenu);
    if (!fn_present()) {
        fn_error = FN_NODRIVER;
        ui_error("FujiNet Config talks to FujiNet through");
        EnterDeskTop();
    }
    if (!fn_long_frames()) {
        ui_message("FujiNet Config needs a newer GEOS:", "its SIO call version 4 or later.");
        EnterDeskTop();
    }
    ui_list_init(&hostList, &hostArea);
    hostList.count = FN_HOSTS;
    hostList.draw = drawHost;
    hostList.picked = hostPicked;
    hostList.opened = hostOpened;
    ui_list_init(&driveList, &driveArea);
    driveList.count = FN_DRIVES;
    driveList.draw = drawDrive;
    driveList.picked = drivePicked;
    ui_list_init(&fileList, &fileArea);
    fileList.draw = drawFile;
    fileList.opened = openFile;
    hostList.sel = 0;                   /* a host highlighted: the cursor keys and RETURN work at once */
    load();
    drawAll();
    otherPressVec = otherPress;
    keyVector = keyPress;
    appMain = appMainTask;
    MainLoop();     /* GEOS runs the app from here on (returning from main would leave to DeskTop) */
}
