/*
 * DOS File Copy for GEOS: files copied between a GEOS disk and an Atari DOS disk, both ways: a downloaded .XEX
 * onto a DOS floppy, to load from DOS; a program off a DOS floppy into GEOS, for the FujiNet Terminal to send.
 * One of the Atari Disk Tools.
 *
 * Two panels: GEOS's files (drive A or B, its data and plain files) at the left, the DOS disk's (D2:, D3: or D4::
 * never D1:, nor D2: while it's GEOS's drive B) at the right, Copy -> and <- Copy between them. A file copied to
 * the DOS disk is named 8.3 (asked, a name made from the GEOS one offered); one copied to GEOS is a data file of
 * class "Atari File" (on a geos-tnfsd drive the folder's plain file), named NAME.EXT.
 *
 * The DOS disks (docs/dev/terminal.md has what they were checked against: real DOS 2.0S and 2.5 disks, atr's mkfs and
 * check, dir2atr's MyDOS):
 *   - VTOC in sector 360: [0] 2 (3: MyDOS with over 1023 sectors), [1-2] usable sectors, [3-4] free, from [10] a
 *     bit a sector (sector 0 first, the high bit first, 1 free); the directory in 361-368, 8 entries of 16 bytes
 *     a sector (a double density one's first 128 bytes): flag, sectors, first sector, name 8 and extension 3;
 *   - DOS 2.0S, 2.0D, 2.5: a sector's last three bytes are the file's number (its directory entry, 0-63) shifted
 *     left 2 with the next sector's top 2 bits, the next sector's low 8 bits, the bytes used (125 a single density
 *     sector holds, 253 a double); flag $42, or $03 for a DOS 2.5 file with a sector over 719. DOS 2.5 (1040
 *     sectors of 128 bytes) keeps the sectors over 719 in a second VTOC, sector 1024: [0-83] sectors 48-719 again,
 *     [84-121] 720-1023, [122-123] their free count (the first VTOC's count is of 0-719 only);
 *   - MyDOS over 1023 sectors (a double-sided double density disk, 1440): the next sector's number in 16 bits
 *     instead (no file number), flag $46; its bitmap still in sector 360 (1440 bits fit).
 * Writing: the data sectors first (taken in order from the lowest free one, as DOS does), then the directory
 * entry, the second VTOC, the VTOC last: stopped or failed before then, nothing on the disk has changed (its
 * sectors still free, nothing pointing at them). A name already on the DOS disk isn't replaced.
 * SpartaDOS and other disks: not a DOS 2 disk, read nothing from them.
 */

#include <geos.h>
#include <string.h>
#include <stdlib.h>
#include "fujinet.h"
#include "ui.h"
#include "download_icon.h"                  /* (build/icons: icons/download.txt: a page with an arrow) */

#define VERSION "1.0"

#define DIR_HEAD ((unsigned char *)0x8200)  /* curDirHead */
#define DISK_NAME (DIR_HEAD + 0x90)
#define DE ((unsigned char *)0x8400)        /* dirEntryBuf: FindFile's */
#define DRIVE_TYPE ((unsigned char *)0x848e)
#define SCREEN ((unsigned char *)0xa038)
#define CLASS "Atari File  V1.0"
#define MAX_FILES 144

/* common/disk.s */
unsigned char __fastcall__ disk_alloc(struct tr_se *ts);
unsigned char disk_free_slot(void);
extern struct tr_se disk_slot_ts;

static struct window win = { 22, 190, 8, 311 };

/* the panels */
#define HEAD_Y 46                           /* the drives' boxes */
#define L_TOP 56                            /* the lists: 9 rows */
#define L_BOT 145
#define G_LEFT 16                           /* GEOS's */
#define G_RIGHT 140
#define D_LEFT 204                          /* the DOS disk's */
#define D_RIGHT 303
#define INFO_Y 156
#define MID_L 147                           /* Copy -> and <- Copy */
#define MID_R 197
#define TO_T 72
#define FROM_T 102
#define BTN_T 168                           /* Close */
#define CLOSE_L 248
#define CLOSE_R 303
#define BAR_T 172
#define BAR_B 180
#define BAR_L 16
#define BAR_R 120

/* ---------------------------------------------------------------- the GEOS side */

/* the lists' rows (sorted by name: the name first in both) and the DOS directory: in FREE_RAM (not the program's
   memory: they didn't fit) */
struct gfile { char name[17]; unsigned data; };                     /* data: its data blocks */
struct dfile { char name[13]; char count[5]; unsigned char e; };    /* e: its directory entry (0-63) */
#define ROW 19                                                      /* (both) */
#define gfiles ((struct gfile *)FREE_RAM)                           /* [MAX_FILES] */
#define dfiles ((struct dfile *)(FREE_RAM + MAX_FILES * ROW))      /* [64] */
#define dirsec ((unsigned char (*)[128])(FREE_RAM + (MAX_FILES + 64) * ROW))  /* [8][128] */
static ui_list glist;
static struct window garea = { L_TOP, L_BOT, G_LEFT, G_RIGHT };

/* ---------------------------------------------------------------- the DOS side */

enum { D_NONE, D_GEOSB, D_NOANSWER, D_NODISK, D_NOTDOS, D_DOS2, D_DOS25, D_MYDOS };
static unsigned char target = 3, dkind;
static unsigned char dd;                    /* 256-byte sectors */
static unsigned dsectors;                   /* the disk's */
static unsigned char vtoc[256], vtoc2[128];
static ui_list dlist;
static struct window darea = { L_TOP, L_BOT, D_LEFT, D_RIGHT };
static unsigned char status[4], percom[12];
static unsigned char sec[256];
static unsigned char dev;

/* the GEOS file stream (reading, and writing) */
static struct tr_se cur, first, next;
static unsigned char blk[256], used, have, err;
static unsigned nblocks;

static unsigned char busy;
static unsigned char gdd = 0xff;            /* the density the GEOS list's sizes were drawn for */
static unsigned char rescanned;             /* the DOS disk read again, not drawn yet */
static char line[80];
static char num[12];
static char dosname[13];

static void menuInfo(void);
static void menuQuit(void);
static void menuRename(void);
static void menuDelete(void);
static void menuKeys(void);

static struct menu geosMenu = {
    { 0, 0, 0, 0 }, 1 | VERTICAL,
    { { "File Copy info", MENU_ACTION, menuInfo } }
};

static struct menu fileMenu = {
    { 0, 0, 0, 0 }, 3 | VERTICAL,
    {
        { "rename DOS file   R", MENU_ACTION, menuRename },
        { "delete DOS file   DEL", MENU_ACTION, menuDelete },
        { "quit   ESC", MENU_ACTION, menuQuit },
    }
};

static struct menu helpMenu = {
    { 0, 0, 0, 0 }, 1 | VERTICAL,
    { { "keys", MENU_ACTION, menuKeys } }
};

static struct menu mainMenu = {
    { 0, UI_MENU_H - 1, 0, 0 }, 3 | HORIZONTAL,
    {
        { "geos", SUB_MENU, &geosMenu },
        { "file", SUB_MENU, &fileMenu },
        { "help", SUB_MENU, &helpMenu },
    }
};

/* the side the keys choose on (0 GEOS's, 1 the DOS disk's): its heading inverted */
static unsigned char side;

/* ---------------------------------------------------------------- drawing */

static void cat_num(unsigned long n)
{
    strcat(line, ultoa(n, num, 10));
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

static void choice_arrow(unsigned char y, unsigned right)
{
    right -= 6;
    y -= 3;
    VerticalLine(0xff, y - 2, y + 2, right);
    VerticalLine(0xff, y - 1, y + 1, right + 1);
    VerticalLine(0xff, y, y, right + 2);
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

static void frame(struct window *a)
{
    ui_rect(a->top - 1, a->bot + 1, a->left - 1, a->right + 1);
    FrameRectangle(0xff);
}

/* a side's heading, inverted if it's the keys' side */
static void heading(unsigned char n)
{
    const char *t = n ? "Atari DOS" : "GEOS";
    unsigned x = n ? D_LEFT : G_LEFT;

    blank(HEAD_Y - 9, HEAD_Y + 2, x - 2, x + ui_width(t) + 1);
    ui_text(t, HEAD_Y, x);
    if (n == side) {
        ui_rect(HEAD_Y - 9, HEAD_Y + 2, x - 2, x + ui_width(t) + 1);
        InvertRectangle();
    }
}

static void setSide(unsigned char n)
{
    side = n;
    heading(0);
    heading(1);
}

static void info(unsigned left, unsigned right, const char *s)
{
    blank(INFO_Y - 8, INFO_Y + 2, left, right);
    ui_text_fit(s, INFO_Y, left, right - left);
}

static void drawButtons(void)
{
    button(TO_T, MID_L, MID_R, "Copy ->", busy || glist.sel == 0xff || dkind < D_DOS2);
    button(FROM_T, MID_L, MID_R, "<- Copy", busy || dlist.sel == 0xff);
    button(BTN_T, CLOSE_L, CLOSE_R, "Close", busy);
}

static void bar(unsigned done, unsigned of)
{
    unsigned x;

    blank(BAR_T - 1, BAR_B + 2, BAR_L, CLOSE_L - 4);
    if (!of)                                /* (0, 0: none) */
        return;
    ui_rect(BAR_T, BAR_B, BAR_L, BAR_R);
    FrameRectangle(0xff);
    x = BAR_L + (unsigned)((unsigned long)(BAR_R - BAR_L) * (done > of ? of : done) / of);
    if (x > BAR_L) {
        SetPattern(1);
        ui_rect(BAR_T, BAR_B, BAR_L, x);
        Rectangle();
    }
    strcpy(line, "sector ");
    cat_num(done);
    ui_text(line, BAR_B, BAR_R + 8);
}

/* a copy done: the bar full, "Completed: n sectors" beside it, till the next click (no dialog: the file is in the list) */
static void copied(unsigned n)
{
    bar(n, n);
    blank(BAR_T - 1, BAR_B + 2, BAR_R + 4, CLOSE_L - 4);
    strcpy(line, "Completed: ");
    cat_num(n);
    strcat(line, n == 1 ? " sector" : " sectors");
    ui_text(line, BAR_B, BAR_R + 8);
}

/* ---------------------------------------------------------------- the GEOS panel */

static unsigned char lower(unsigned char c)
{
    return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

/* rows of ROW bytes, a name first: by name, upper and lower case alike (an insertion sort: 144 at most) */
static void sort(char *base, unsigned char n)
{
    static char t[ROW];
    unsigned char i, j;
    const char *a, *b;

    for (i = 1; i < n; ++i) {
        memcpy(t, base + i * ROW, ROW);
        for (j = i; j; --j) {
            for (a = base + (j - 1) * ROW, b = t; *a && lower(*a) == lower(*b); ++a, ++b)
                ;
            if (lower(*a) <= lower(*b))
                break;
            memcpy(base + j * ROW, base + (j - 1) * ROW, ROW);
        }
        memcpy(base + j * ROW, t, ROW);
    }
}

static void gscan(void)
{
    struct tr_se ts;
    unsigned char i, k, *e;

    glist.count = 0;
    ts.track = DIR_HEAD[0];
    ts.sector = DIR_HEAD[1];
    while (ts.track && !GetBlock(&ts, (char *)blk)) {
        for (i = 0; i < 8; ++i) {
            e = blk + 2 + i * 32;
            if (!e[0] || e[21] || (e[22] && e[22] != DATA) || glist.count == MAX_FILES)
                continue;
            for (k = 0; k < 16 && e[3 + k] != 0xa0; ++k)
                gfiles[glist.count].name[k] = e[3 + k];
            gfiles[glist.count].name[k] = 0;
            gfiles[glist.count++].data = (e[28] | e[29] << 8) - (e[19] != 0);    /* (less its header block) */
        }
        ts.track = blk[0];
        ts.sector = blk[1];
    }
    sort(FREE_RAM, glist.count);
}

/* the DOS sectors a file of `data` GEOS blocks takes on the DOS disk (its density): at most */
static unsigned need(unsigned data)
{
    unsigned char room = (dd ? 256 : 128) - 3;
    return data ? (unsigned)(((unsigned long)data * 254 + room - 1) / room) : 1;
}

/* a GEOS file: its name, and at the right the DOS sectors it would take */
static void grow(unsigned char n, unsigned char y, unsigned left, unsigned right)
{
    utoa(need(gfiles[n].data), num, 10);
    ui_text_fit(gfiles[n].name, y, left, right - left - ui_width(num) - 6);
    PutString(num, y, right - ui_width(num));
}

static void drawGeos(void)
{
    unsigned char k;

    strcpy(line, "A");
    line[0] += curDrive - 8;
    box(HEAD_Y, G_LEFT + 44, G_LEFT + 84, line);
    if (DRIVE_TYPE[1])
        choice_arrow(HEAD_Y, G_LEFT + 84);
    gscan();
    glist.sel = glist.count ? 0 : 0xff;     /* the first file chosen: the keys work at once */
    if (glist.top >= glist.count)
        glist.top = 0;
    ui_list_draw(&glist);
    gdd = dd;
    strcpy(line, "Drive A: ");
    line[6] += curDrive - 8;
    for (k = 0; k < 16 && DISK_NAME[k] != 0xa0; ++k)
        line[9 + k] = DISK_NAME[k];
    line[9 + k] = 0;
    strcat(line, ", ");
    cat_num(CalcBlksFree() / 4);
    strcat(line, "K free");
    info(G_LEFT, MID_R, line);
}

/* ---------------------------------------------------------------- the DOS disk: its sectors */

static unsigned char sio(unsigned char cmd, unsigned char dir, unsigned char *buf, unsigned len, unsigned n,
                         unsigned char timeout)
{
    return fn_cmd(dev, cmd, dir, buf, len, n & 0xff, n >> 8, timeout);
}

/* a sector's size on the wire: a double density disk's first three are 128 bytes */
static unsigned ssize(unsigned n)
{
    return dd && n > 3 ? 256 : 128;
}

static unsigned char rd(unsigned n, unsigned char *p)
{
    return sio('R', FN_READ, p, ssize(n), n, 7) == FN_OK;
}

static unsigned char wr(unsigned n, unsigned char *p)
{
    return sio('W', FN_WRITE, p, ssize(n), n, 10) == FN_OK;
}

/* sector n free in the bitmap (DOS 2.5's over 719: the second VTOC's) */
static unsigned char *bitbyte(unsigned n, unsigned char *mask)
{
    *mask = 0x80 >> (n & 7);
    if (dkind == D_DOS25 && n >= 720)
        return vtoc2 + 84 + ((n - 720) >> 3);
    return vtoc + 10 + (n >> 3);
}

static unsigned char is_free(unsigned n)
{
    unsigned char m;
    return (*bitbyte(n, &m) & m) != 0;
}

static void take_sector(unsigned n)
{
    unsigned char m, *p = bitbyte(n, &m);
    *p &= ~m;
    if (dkind == D_DOS25) {
        if (n >= 720) {
            if (!vtoc2[122]--)
                --vtoc2[123];
        } else {
            if (n >= 48)                    /* (the second VTOC's copy of 48-719) */
                vtoc2[(n - 48) >> 3] &= ~m;
            if (!vtoc[3]--)
                --vtoc[4];
        }
    } else if (!vtoc[3]--) {
        --vtoc[4];
    }
}

static void free_sector(unsigned n)
{
    unsigned char m, *p = bitbyte(n, &m);
    if (*p & m)                             /* (free already: not counted twice) */
        return;
    *p |= m;
    if (dkind == D_DOS25) {
        if (n >= 720) {
            if (!++vtoc2[122])
                ++vtoc2[123];
        } else {
            if (n >= 48)
                vtoc2[(n - 48) >> 3] |= m;
            if (!++vtoc[3])
                ++vtoc[4];
        }
    } else if (!++vtoc[3]) {
        ++vtoc[4];
    }
}

static unsigned dfree(void)
{
    return (vtoc[3] | vtoc[4] << 8) + (dkind == D_DOS25 ? vtoc2[122] | vtoc2[123] << 8 : 0);
}

/* the highest sector files can use (what the bitmap marks free up to it: DOS 2.0's 720 isn't) */
static unsigned dlast(void)
{
    return dkind == D_MYDOS ? dsectors : dkind == D_DOS25 || dsectors > 1023 ? 1023 : dsectors;
}

/* the next free sector after n, 0 none */
static unsigned next_free(unsigned n)
{
    unsigned last = dlast();
    while (++n <= last)
        if (n < 360 || n > 368)
            if (is_free(n))
                return n;
    return 0;
}

/* ---------------------------------------------------------------- the DOS disk: what's on it */

static void drow(unsigned char n, unsigned char y, unsigned left, unsigned right)
{
    PutString(dfiles[n].name, y, left);
    PutString(dfiles[n].count, y, right - ui_width(dfiles[n].count));
}

static unsigned char *dentry(unsigned char i)
{
    return dirsec[i >> 3] + (i & 7) * 16;
}

/* an entry in use: any flag but none or deleted ($42, $46, and DOS 2.5's $03 without the $40) */
static unsigned char in_use(const unsigned char *e)
{
    return e[0] && !(e[0] & 0x80);
}

/* "GAME.XEX" from an entry */
static void entry_name(unsigned char *e, char *out)
{
    unsigned char k;
    char *p = out;
    for (k = 0; k < 8 && e[5 + k] != ' '; ++k)
        *p++ = e[5 + k];
    if (e[13] != ' ') {
        *p++ = '.';
        for (k = 0; k < 3 && e[13 + k] != ' '; ++k)
            *p++ = e[13 + k];
    }
    *p = 0;
}

static void dscan(void)
{
    unsigned char i, *e;

    dev = 0x30 + target;
    dkind = D_NONE;
    dlist.count = 0;
    dlist.sel = 0xff;
    if (target == 2 && DRIVE_TYPE[1]) {
        dkind = D_GEOSB;
        return;
    }
    dkind = D_NOANSWER;
    if (sio('S', FN_READ, status, 4, 0, 5) != FN_OK)
        return;
    dd = (status[0] & 0x20) != 0;
    if (sio('N', FN_READ, percom, 12, 0, 5) == FN_OK) {
        dsectors = percom[0] * (percom[2] << 8 | percom[3]) * (percom[4] + 1);
        dd = (percom[6] << 8 | percom[7]) == 256;
    } else {
        dsectors = status[0] & 0x80 ? 1040 : 720;
    }
    dkind = D_NODISK;
    if (!rd(360, vtoc))
        return;
    dkind = D_NOTDOS;
    if (vtoc[0] != 2 && vtoc[0] != 3)
        return;
    if (!dd && dsectors == 1040 && (vtoc[1] | vtoc[2] << 8) == 1010) {
        if (!rd(1024, vtoc2))
            return;
        dkind = D_DOS25;
    } else if (dsectors > 1023) {
        if (!dd || 10 + (dsectors + 8) / 8 > 256)   /* (the bitmap in sector 360 alone) */
            return;
        dkind = D_MYDOS;
    } else {
        dkind = D_DOS2;
    }
    for (i = 0; i < 8; ++i) {
        if (!rd(361 + i, sec)) {
            dkind = D_NODISK;
            return;
        }
        memcpy(dirsec[i], sec, 128);
    }
    for (i = 0; i < 64; ++i) {
        e = dentry(i);
        if (!in_use(e))
            continue;
        dfiles[dlist.count].e = i;
        entry_name(e, dfiles[dlist.count].name);
        utoa(e[1] | e[2] << 8, dfiles[dlist.count].count, 10);
        ++dlist.count;
    }
    sort((char *)dfiles, dlist.count);
}

static void drawDos(void)
{
    strcpy(line, "D2:");
    line[1] += target - 2;
    box(HEAD_Y, D_LEFT + 52, D_LEFT + 92, line);
    choice_arrow(HEAD_Y, D_LEFT + 92);
    dlist.top = 0;
    if (dlist.sel == 0xff && dlist.count)
        dlist.sel = 0;
    ui_list_draw(&dlist);
    switch (dkind) {
    case D_GEOSB: strcpy(line, "GEOS's drive B"); break;
    case D_NOANSWER: strcpy(line, "No answer"); break;
    case D_NODISK: strcpy(line, "No disk, or not formatted"); break;
    case D_NOTDOS: strcpy(line, "Not a DOS 2 disk"); break;
    default:
        strcpy(line, dkind == D_DOS25 ? "DOS 2.5, " : dkind == D_MYDOS ? "MyDOS, " : dd ? "DOS 2.0D, " : "DOS 2.0S, ");
        cat_num(dfree());
        strcat(line, " free");
    }
    info(D_LEFT, win.right - 4, line);
    if (gdd != dd) {                        /* (the GEOS files' sizes are this density's sectors) */
        gdd = dd;
        ui_list_draw(&glist);
    }
}

/* ---------------------------------------------------------------- the GEOS file: reading and writing */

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

/* up to n bytes of the GEOS file into p: how many (0 at its end) */
static unsigned gread(unsigned char *p, unsigned n)
{
    unsigned got = 0;
    while (got < n) {
        if (used == have && !next_block())
            break;
        p[got++] = blk[2 + used++];
    }
    return got;
}

static unsigned char gmore(void)
{
    return used < have || cur.track;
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

static void gwrite(const unsigned char *p, unsigned n)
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

/* the GEOS file ended: its header, directory entry, BAM; 0 saved or a GEOS error */
static unsigned char gfinish(const char *name)
{
    struct fileheader *h = (struct fileheader *)blk;
    struct tr_se hdr;
    unsigned char off, *e, i;

    blk[0] = 0;
    blk[1] = used + 1;
    put_blk();
    alloc(&hdr);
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
    strcpy(h->note, "An Atari DOS file, copied by DOS File Copy.");
    cur = hdr;
    put_blk();
    if (err)
        return err;
    off = disk_free_slot();
    if (!off)
        return FULL_DIRECTORY;
    e = (unsigned char *)0x8000 + off;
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

/* ---------------------------------------------------------------- copying */

static void problem(const char *l1, const char *l2)
{
    ui_message(l1, l2);
}

static unsigned char stopped(void)
{
    return GetNextChar() == KEY_LARROW;     /* ESC */
}

/* an 8.3 name, upper case, letters and digits (the first a letter), into a directory entry's 11 bytes: 1 good */
static unsigned char dos_name(const char *s, unsigned char *out)
{
    unsigned char n = 0, c;

    memset(out, ' ', 11);
    while ((c = *s++) && c != '.') {
        if (c >= 'a' && c <= 'z')
            c -= 32;
        if (n == 8 || !((c >= 'A' && c <= 'Z') || (n && c >= '0' && c <= '9')))
            return 0;
        out[n++] = c;
    }
    if (!n)
        return 0;
    if (c == '.')
        for (n = 8; (c = *s++) != 0; ++n) {
            if (c >= 'a' && c <= 'z')
                c -= 32;
            if (n == 11 || !((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')))
                return 0;
            out[n] = c;
        }
    return 1;
}

/* a DOS name from a GEOS one: its letters and digits, 8 before the last dot and 3 after it */
static void suggest(const char *g)
{
    const char *dot = strrchr(g, '.');
    unsigned char n = 0, c;
    char *p = dosname;

    for (; *g && g != dot && n < 8; ++g) {
        c = *g;
        if (c >= 'a' && c <= 'z')
            c -= 32;
        if ((c >= 'A' && c <= 'Z') || (n && c >= '0' && c <= '9')) {
            *p++ = c;
            ++n;
        }
    }
    if (!n)
        *p++ = 'F';
    if (dot) {
        *p++ = '.';
        for (n = 0, ++dot; *dot && n < 3; ++dot) {
            c = *dot;
            if (c >= 'a' && c <= 'z')
                c -= 32;
            if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) {
                *p++ = c;
                ++n;
            }
        }
    }
    *p = 0;
}

/* the name dialog: what's copied where, and the name, a field with its label */
#define N_TOP 48
#define N_BOT 127
#define N_LEFT 16
#define N_RIGHT 303
#define N_LABEL_Y 42                        /* (the label's baseline; the field's top 6 above it: the font's) */
#define N_FIELD_X 176

static void nameFrame(void)
{
    ui_rect(N_TOP + N_LABEL_Y - 9, N_TOP + N_LABEL_Y + 4, N_LEFT + N_FIELD_X - 4, N_LEFT + N_FIELD_X + 92);
    FrameRectangle(0xff);
}

/* (the field first: it takes r5, which drawing text can change) */
static const dlgBoxStr nameDialog = {
    DB_SETPOS(1, N_TOP, N_BOT, N_LEFT, N_RIGHT),
    DB_GETSTR(N_FIELD_X, N_LABEL_Y - 6, 0x0c, 12),
    DB_TXTSTR(16, 18, line),
    DB_TXTSTR(16, N_LABEL_Y, "Name on the DOS disk (8.3):"),
    DB_USRROUT(nameFrame),
    DB_ICON(OK, 1, 56),
    DB_ICON(CANCEL, 29, 56),
    DB_END
};

/* the DOS name: asked (dosname offered; line the dialog's first line, the drive to be added), checked, and not on
   the DOS disk already (the disk read again, as it is now: skip, the entry being renamed): 1 */
/* the DOS disk read again before changing it (it may have been swapped, or changed elsewhere, since it was listed),
   not drawn: 1 a DOS disk, and entry n (0xff: none) still the file named was (11 bytes) */
static unsigned char reread(unsigned char n, const unsigned char *was)
{
    unsigned char *e;

    rescanned = 1;
    dscan();
    if (dkind < D_DOS2)
        return 0;
    if (n != 0xff) {
        e = dentry(n);
        if (!in_use(e) || memcmp(e + 5, was, 11)) {
            problem("The DOS disk has changed.", "Nothing was done.");
            return 0;
        }
    }
    return 1;
}

/* the DOS list as the disk is: read again if it was changed here, drawn if it was read again */
static void dos_done(unsigned char changed)
{
    if (changed)
        dscan();
    if (changed || rescanned) {
        drawDos();
        drawButtons();
    }
    rescanned = 0;
}

static unsigned char ask_name(unsigned char *e11, unsigned char n, const unsigned char *was)
{
    unsigned char i, *e;

    strcat(line, "D2:");
    line[strlen(line) - 2] += target - 2;
    r5 = (unsigned)dosname;
    i = DoDlgBox(&nameDialog);
    if ((i != OK && i != DBGETSTRING) || !dosname[0])
        return 0;
    if (!dos_name(dosname, e11)) {
        problem("That isn't a DOS name: up to 8 letters and digits,", "a dot, up to 3 more (GAME.XEX).");
        return 0;
    }
    if (!reread(n, was))
        return 0;
    for (i = 0; i < 64; ++i) {
        e = dentry(i);
        if (i != n && in_use(e) && !memcmp(e + 5, e11, 11)) {
            problem("File already exists.", "Use file menu to rename or delete.");
            return 0;
        }
    }
    return 1;
}

/* directory entry n's sector written (a double density sector's other 128 bytes kept), and with vtocs the VTOCs
   after it: 1 done */
static unsigned char write_dir(unsigned char n, unsigned char vtocs)
{
    unsigned s = 361 + (n >> 3);

    if (rd(s, sec)) {
        memcpy(sec, dirsec[n >> 3], 128);
        if (wr(s, sec) && (!vtocs || ((dkind != D_DOS25 || wr(1024, vtoc2)) && wr(360, vtoc))))
            return 1;
    }
    problem("The DOS disk's directory couldn't be written.", "It may need DOS's own check.");
    return 0;
}

/* the file selected in the DOS list: its entry (line its name); 0 none, or locked */
static unsigned char *dos_selected(void)
{
    unsigned char *e;

    if (!busy)
        bar(0, 0);
    if (busy || dlist.sel == 0xff) {
        problem("Select a file on the DOS disk first.", "");
        return 0;
    }
    e = dentry(dfiles[dlist.sel].e);
    entry_name(e, dosname);
    if (e[0] & 0x20) {
        problem("It's locked: unlock it in DOS first.", dosname);
        return 0;
    }
    return e;
}

static void menuRename(void)
{
    unsigned char e11[11], was[11], n, *e;

    GotoFirstMenu();
    if (!(e = dos_selected()))
        return;
    n = dfiles[dlist.sel].e;
    memcpy(was, e + 5, 11);
    strcpy(line, "Rename ");
    strcat(line, dosname);
    strcat(line, " on ");
    if (!ask_name(e11, n, was)) {           /* (the disk read again: the entry as it is now) */
        dos_done(0);
        return;
    }
    memcpy(dentry(n) + 5, e11, 11);
    write_dir(n, 0);
    dos_done(1);                            /* (the list shows the new name: no message) */
}

static void menuDelete(void)
{
    unsigned char was[11], *e, n, room, big;
    unsigned s, count, max;

    GotoFirstMenu();
    if (!(e = dos_selected()))
        return;
    n = dfiles[dlist.sel].e;
    memcpy(was, e + 5, 11);
    strcpy(line, "Delete ");
    strcat(line, dosname);
    strcat(line, " from D2:?");
    line[strlen(line) - 3] += target - 2;
    if (DlgBoxYesNo(line, "") != YES)
        return;
    if (!reread(n, was)) {                  /* (as the disk is now) */
        dos_done(0);
        return;
    }
    e = dentry(n);
    room = (dd ? 256 : 128) - 3;
    big = (e[0] & 0x04) != 0 || dkind == D_MYDOS;
    s = e[3] | e[4] << 8;
    max = (e[1] | e[2] << 8) + 2;
    for (count = 0; s; ++count) {           /* its sectors freed (in the VTOC here: written last) */
        if (count >= max || s > dsectors || !rd(s, sec) || (!big && sec[room] >> 2 != n)) {
            strcpy(line, "The file's sector ");
            cat_num(s);
            strcat(line, " isn't right.");
            problem(line, "Nothing was deleted (the disk may need DOS's own check).");
            goto done;
        }
        free_sector(s);
        s = big ? sec[room] << 8 | sec[room + 1] : (sec[room] & 3) << 8 | sec[room + 1];
    }
    e[0] = 0x80;                            /* the entry, then the VTOCs */
    write_dir(n, 1);
done:
    dos_done(1);                            /* (the list shows it gone: no message) */
}

/* GEOS -> DOS */
static void to_dos(void)
{
    unsigned char e11[11], slot, i, *e, room, big, over719 = 0, ok = 0;
    unsigned s, nxt, count, blocks, least, n, start = 0;
    const char *gname = gfiles[glist.sel].name;

    suggest(gname);
    strcpy(line, "Copy ");
    strcat(line, gname);
    strcat(line, " to the disk in ");
    if (!ask_name(e11, 0xff, 0)) {
        dos_done(0);
        return;
    }
    slot = 0xff;
    for (i = 0; i < 64; ++i) {
        e = dentry(i);
        if (slot == 0xff && !in_use(e))
            slot = i;
    }
    if (slot == 0xff) {
        problem("The DOS disk's directory is full", "(64 files).");
        goto done;
    }
    room = (dd ? 256 : 128) - 3;
    big = dkind == D_MYDOS;
    FindFile(gname);
    blocks = gfiles[glist.sel].data;        /* (the last one part full: the fewest it can take) */
    least = blocks > 1 ? (unsigned)(((unsigned long)(blocks - 1) * 254 + room) / room) : 1;
    if (least > dfree()) {
        strcpy(line, "It needs at least ");
        cat_num(least);
        strcat(line, " sectors, the disk has ");
        cat_num(dfree());
        strcat(line, ".");
        problem(line, "It doesn't fit.");
        goto done;
    }
    busy = 1;
    drawButtons();
    cur.track = DE[1];
    cur.sector = DE[2];
    used = have = 0;
    s = next_free(0);
    count = 0;
    for (;;) {                              /* the data, each sector linked to the next */
        if (!s) {
            problem("It doesn't fit on the DOS disk.", "Nothing there was changed.");
            goto done;
        }
        if (stopped()) {
            problem("Stopped.", "Nothing on the DOS disk was changed.");
            goto done;
        }
        memset(sec, 0, sizeof(sec));
        n = gread(sec, room);
        take_sector(s);
        ++count;
        nxt = gmore() ? next_free(s) : 0;
        if (gmore() && !nxt) {
            problem("It doesn't fit on the DOS disk.", "Nothing there was changed.");
            goto done;
        }
        sec[room] = big ? nxt >> 8 : slot << 2 | nxt >> 8;
        sec[room + 1] = nxt;
        sec[room + 2] = n;
        if (count == 1)
            start = s;
        if (s >= 720)                       /* (DOS 2.5: a file with a sector over 719 is flagged $03) */
            over719 = 1;
        if (!wr(s, sec)) {
            strcpy(line, "Sector ");
            cat_num(s);
            strcat(line, " couldn't be written.");
            problem(line, "Nothing on the DOS disk was changed.");
            goto done;
        }
        if (!(count & 7))
            bar(count, need(blocks));
        if (!nxt)
            break;
        s = nxt;
    }
    bar(count, count);                      /* (full: drawn every 8 sectors, of an estimate) */
    e = dentry(slot);                       /* the entry, then the VTOCs */
    e[0] = big ? 0x46 : dkind == D_DOS25 && over719 ? 0x03 : 0x42;
    e[1] = count;
    e[2] = count >> 8;
    e[3] = start;
    e[4] = start >> 8;
    memcpy(e + 5, e11, 11);
    ok = write_dir(slot, 1);
done:
    busy = 0;
    dos_done(1);                            /* (as it is: a stop leaves the VTOC read again) */
    if (ok)
        copied(count);
    else
        bar(0, 0);
}

/* DOS -> GEOS */
static void to_geos(void)
{
    unsigned char *e, fno, room, big, n, guard, ok = 0;
    unsigned s, count, max;
    char gname[17];

    fno = dfiles[dlist.sel].e;
    e = dentry(fno);
    entry_name(e, gname);
    if (!FindFile(gname)) {
        if (DlgBoxYesNo("There's a GEOS file of that name.", "Replace it?") != YES)
            return;
        if (DeleteFile(gname)) {
            problem("Couldn't delete it.", gname);
            return;
        }
    }
    room = (dd ? 256 : 128) - 3;
    big = (e[0] & 0x04) != 0 || dkind == D_MYDOS;
    s = e[3] | e[4] << 8;
    max = (e[1] | e[2] << 8) + 2;           /* (a chain longer than the entry says: a loop, a damaged disk) */
    busy = 1;
    drawButtons();
    GetDirHead();
    err = used = 0;
    nblocks = 0;
    cur.track = cur.sector = 0;
    alloc(&cur);
    first = cur;
    for (count = 0; s && !err; ++count) {
        if (stopped()) {
            GetDirHead();
            problem("Stopped.", "Nothing was saved.");
            goto done;
        }
        guard = count >= max;
        if (guard || s > dsectors || !rd(s, sec) || (!big && sec[room] >> 2 != fno)) {
            GetDirHead();
            strcpy(line, "The file's sector ");
            cat_num(s);
            strcat(line, guard ? " goes round in a loop." : " couldn't be read, or isn't its.");
            problem(line, "Nothing was saved (the DOS disk may be damaged).");
            goto done;
        }
        n = sec[room + 2];
        if (n > room)
            n = room;
        gwrite(sec, n);
        s = big ? sec[room] << 8 | sec[room + 1] : (sec[room] & 3) << 8 | sec[room + 1];
        if (!(count & 7))
            bar(count, max - 2);
    }
    if (!err)
        bar(count, count);
    if (err || (err = gfinish(gname)) != 0) {
        GetDirHead();
        problem(err == FULL_DIRECTORY ? "GEOS's directory is full." : err == INSUFF_SPACE ? "The GEOS disk is full."
                : "The GEOS disk had an error.", "Nothing was saved.");
        goto done;
    }
    ok = 1;
done:
    busy = 0;
    drawGeos();
    drawButtons();
    if (ok)
        copied(count);
    else
        bar(0, 0);
}

/* ---------------------------------------------------------------- clicks */

static unsigned char in(unsigned char top, unsigned char bot, unsigned left, unsigned right)
{
    return mouseYPos >= top && mouseYPos <= bot && mouseXPos >= left && mouseXPos <= right;
}

/* GEOS's drive (8 or 9), the DOS disk's (2-4), read and shown */
static void geosDrive(unsigned char d)
{
    SetDevice(d);
    OpenDisk();
    drawGeos();
    drawButtons();
}

static void dosDrive(unsigned char d)
{
    target = d;
    info(D_LEFT, win.right - 4, "asking the drive...");
    dscan();
    drawDos();
    drawButtons();
}

static void click(void)
{
    if (mouseData & 0x80)
        return;
    if (!busy)
        bar(0, 0);                          /* (a copy's "Completed": till something else is done) */
    if (ui_list_click(&glist)) {
        setSide(0);
        drawButtons();
    } else if (ui_list_click(&dlist)) {
        setSide(1);
        drawButtons();
    } else if (in(HEAD_Y - 9, HEAD_Y + 3, G_LEFT + 44, G_LEFT + 84) && DRIVE_TYPE[1]) {
        geosDrive(curDrive ^ 1);
    } else if (in(HEAD_Y - 9, HEAD_Y + 3, D_LEFT + 52, D_LEFT + 92)) {
        dosDrive(target < 4 ? target + 1 : 2);
    } else if (in(TO_T, TO_T + 14, MID_L, MID_R)) {
        if (glist.sel != 0xff && dkind >= D_DOS2)
            to_dos();
    } else if (in(FROM_T, FROM_T + 14, MID_L, MID_R)) {
        if (dlist.sel != 0xff)
            to_geos();
    } else if (in(BTN_T, BTN_T + 14, CLOSE_L, CLOSE_R)) {
        EnterDeskTop();
    }
}

static void keyPress(void)
{
    char k = keyData;

    if (busy)
        return;
    bar(0, 0);                              /* (a copy's "Completed": till something else is done) */
    if (k >= 'a' && k <= 'z')
        k -= 'a' - 'A';
    if (k == TAB) {
        setSide(side ^ 1);
    } else if (k == KEY_RIGHT || k == '*' || (k == CR && !side)) {
        if (glist.sel != 0xff && dkind >= D_DOS2)
            to_dos();
    } else if (k == KEY_LEFT || k == '+' || (k == CR && side)) {
        if (dlist.sel != 0xff)
            to_geos();
    } else if ((k == 'A' || k == 'B') && DRIVE_TYPE[1]) {
        if (curDrive != k - 'A' + 8)
            geosDrive(k - 'A' + 8);
    } else if (k >= '2' && k <= '4') {
        dosDrive(k - '0');
    } else if (k == 'R') {
        menuRename();
    } else if (k == KEY_DELETE) {
        menuDelete();
    } else if (UI_KEY_BACK(k)) {
        EnterDeskTop();
    } else if (ui_list_key(side ? &dlist : &glist, k)) {
        drawButtons();
    }
}

/* the help menu's keys */
#define KX 12               /* the keys' column, and their meaning's */
#define MX 96
#define LN(n) (14 + 10 * (n))

static const dlgBoxStr keysBox = {
    DB_SETPOS(1, 24, 175, 16, 303),
    DB_TXTSTR(KX, LN(0), CBOLDON "Choosing"),
    DB_TXTSTR(KX, LN(1), CPLAINTEXT "TAB"),
    DB_TXTSTR(MX, LN(1), "GEOS's side, or the DOS disk's"),
    DB_TXTSTR(KX, LN(2), "up, down (- =)"),
    DB_TXTSTR(MX, LN(2), "a file on that side"),
    DB_TXTSTR(KX, LN(3), "A, B"),
    DB_TXTSTR(MX, LN(3), "GEOS's drive A or B"),
    DB_TXTSTR(KX, LN(4), "2, 3, 4"),
    DB_TXTSTR(MX, LN(4), "the DOS disk's drive"),
    DB_TXTSTR(KX, LN(5) + 3, CBOLDON "Copying"),
    DB_TXTSTR(KX, LN(6) + 3, CPLAINTEXT "RETURN"),
    DB_TXTSTR(MX, LN(6) + 3, "the file to the other side"),
    DB_TXTSTR(KX, LN(7) + 3, "-> (*)"),
    DB_TXTSTR(MX, LN(7) + 3, "GEOS's file to the DOS disk"),
    DB_TXTSTR(KX, LN(8) + 3, "<- (+)"),
    DB_TXTSTR(MX, LN(8) + 3, "the DOS disk's file to GEOS"),
    DB_TXTSTR(KX, LN(9) + 6, CBOLDON "The DOS disk's file"),
    DB_TXTSTR(KX, LN(10) + 6, CPLAINTEXT "R;  DEL"),
    DB_TXTSTR(MX, LN(10) + 6, "rename it;  delete it"),
    DB_TXTSTR(KX, LN(11) + 9, "ESC"),
    DB_TXTSTR(MX, LN(11) + 9, "close"),
    DB_ICON(OK, 28, 128),
    DB_END
};

static void menuKeys(void)
{
    GotoFirstMenu();
    DoDlgBox(&keysBox);
}

/* ---------------------------------------------------------------- the program */

static void menuInfo(void)
{
    GotoFirstMenu();
    ui_about("DOS File Copy " VERSION, "files between GEOS and Atari DOS");
}

static void menuQuit(void)
{
    EnterDeskTop();
}

void main(void)
{
    ui_background();
    ui_window(&win, "DOS File Copy");
    ui_menu(&mainMenu);
    if (!fn_present()) {
        fn_error = FN_NODRIVER;
        ui_error("DOS File Copy reads disks through");
        EnterDeskTop();
    }
    UseSystemFont();
    setSide(0);
    ui_list_init(&glist, &garea);
    glist.draw = grow;
    ui_list_init(&dlist, &darea);
    dlist.draw = drow;
    frame(&garea);
    frame(&darea);
    if (!DRIVE_TYPE[1])
        target = 2;
    drawGeos();
    info(D_LEFT, win.right - 4, "asking the drive...");
    dscan();
    drawDos();
    drawButtons();
    otherPressVec = click;
    keyVector = keyPress;
    MainLoop();
}
