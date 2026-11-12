/*
 * FujiNet Terminal, record 1: the phone book. (See term.h.)
 *
 * Its screen is a GEOS window with a list of the entries (name, type, host), the menu bar on: entry -> connect,
 * new..., edit..., delete, options...; file -> connect to... (typed, as before), quit. The entry dialog is record
 * 3's (pbedit.c). A double click or RETURN
 * connects. The selected entry moves up or down with the arrows at the bottom right ("Move entry:") or OPTION+up,
 * OPTION+down (CP/M stays first). The file "Phone Book" is read into the screen copy's memory (PB_HEAD, PB_ENTRY) while the screen is up,
 * and written whole when an entry changes. The first entry, CP/M, is there from the start and can't be deleted.
 *
 * What needs another record (connecting, the options dialog, quitting) is left in pb_action for record 0.
 */

#include <geos.h>
#include <string.h>
#include "fujinet.h"
#include "datafile.h"
#include "phonebook_icon.h"         /* (build/icons: icons/phonebook.txt) */
#include "term.h"

#define PB_NAME "Phone Book"
#define PB_CLASS "FujiTerm Book V1.0"
#define PB_VERSION 1

const char *const pb_kinds[] = { "", "CP/M", "telnet", "SSH", "TCP", "devicespec" };

/* ---------------------------------------------------------------- the file */

/* the file read (or a new phone book with CP/M); the options a session changed put in its entry, and saved */
void pb_load(void)
{
    pb_head_t *h = PB_HEAD;

    if (FindFile(PB_NAME) || ReadFile(&dirEntryBuf.n_block, (char *)h, 160 * (PB_MAX + 1))
        || memcmp(h->magic, "FTPB", 4) || h->version != PB_VERSION || h->count > PB_MAX) {
        memset(h, 0, sizeof(*h));
        memcpy(h->magic, "FTPB", 4);
        h->version = PB_VERSION;
        h->count = 1;
        memset(PB_ENTRY(0), 0, sizeof(pb_entry_t));
        PB_ENTRY(0)->kind = K_CPM;
        PB_ENTRY(0)->emul = E_ADM3A;
        PB_ENTRY(0)->opts = opt_def;
        strcpy(PB_ENTRY(0)->name, "CP/M (RunCPM)");
    }
    if (sess_opts && sess_entry < h->count) {
        PB_ENTRY(sess_entry)->opts = opt;
        PB_ENTRY(sess_entry)->emul = emul;
        pb_saved();
    }
    sess_opts = 0;
}

/* 0 written, or a GEOS error */
unsigned char pb_save(void)
{
    /* (the header made in RXBUF: the phone book ends before it) */
    return save_data(PB_NAME, PB_CLASS, phonebook_icon, PB_HEAD, 160 * (PB_HEAD->count + 1), (struct fileheader *)RXBUF);
}

void pb_saved(void)
{
    if (pb_save())
        ui_message("Couldn't save the phone book", "on the disk.");
}

/* ---------------------------------------------------------------- the screen */

static struct window win = { 18, 194, 4, 315 };
static struct window area;
static ui_list list;

#define COL_TYPE 120                    /* the columns: name, type, host */
#define COL_HOST 176
/* the bottom line: what connects at the left, "Move entry:" and its two arrows at the right */
#define MOVE_X 216
#define UP_X 280                        /* (a card's edge: the arrows are a bitmap) */
#define DOWN_X 296
#define ARROW_W 12

static void row(unsigned char n, unsigned char y, unsigned left, unsigned right)
{
    pb_entry_t *e = PB_ENTRY(n);
    ui_text_fit(e->name, y, left, COL_TYPE - left - 4);
    ui_text_fit(pb_kinds[e->kind], y, COL_TYPE, COL_HOST - COL_TYPE - 4);
    if (e->kind == K_SSH && e->user[0]) {
        strcat(strcat(strcpy(line, e->user), "@"), e->host);
        ui_text_fit(line, y, COL_HOST, right - COL_HOST);
    } else {
        ui_text_fit(e->kind == K_CPM ? "FujiNet" : e->host, y, COL_HOST, right - COL_HOST);
    }
}

static void picked(unsigned char n)
{
    if (n != 0xff)
        pb_sel = n;
}

static void opened(unsigned char n)
{
    if (n == 0xff)
        return;
    pb_sel = n;
    pb_action = PA_CONNECT;
}

static void mConnect(void);
static void mNew(void);
static void mEdit(void);
static void mDelete(void);
static void mOptions(void);
static void mQuick(void);
static void mMaster(void);
static void mForget(void);
static void mQuit(void);
static void mKeys(void);

static struct menu fileMenu = {
    { 0, 0, 0, 0 }, 5 | VERTICAL,
    {
        { "connect to...", MENU_ACTION, mQuick },
        { "language", SUB_MENU, &langMenu },        /* (term.c's) */
        { "master password...", MENU_ACTION, mMaster },
        { "forget saved passwords", MENU_ACTION, mForget },
        { "quit", MENU_ACTION, mQuit },
    }
};

static struct menu entryMenu = {
    { 0, 0, 0, 0 }, 5 | VERTICAL,
    {
        { "connect", MENU_ACTION, mConnect },
        { "new...", MENU_ACTION, mNew },
        { "edit...", MENU_ACTION, mEdit },
        { "delete", MENU_ACTION, mDelete },
        { "options...", MENU_ACTION, mOptions },
    }
};

static struct menu helpMenu = {
    { 0, 0, 0, 0 }, 1 | VERTICAL,
    {
        { "keys...", MENU_ACTION, mKeys },
    }
};

static struct menu mainMenu = {
    { 0, UI_MENU_H - 1, 0, 0 }, 4 | HORIZONTAL,
    {
        { "geos", SUB_MENU, &geosMenu },
        { "file", SUB_MENU, &fileMenu },
        { "entry", SUB_MENU, &entryMenu },
        { "help", SUB_MENU, &helpMenu },
    }
};

/* the arrows: a framed box with a triangle up, one with a triangle down (one bitmap, 4 cards by 9 lines) */
static const unsigned char arrowPic[] = {
    0xa4, 0xff, 0xf0, 0xff, 0xf0, 0x80, 0x10, 0x80, 0x10, 0x86, 0x10, 0x80, 0x10, 0x8f, 0x10, 0xbf, 0xd0, 0x9f, 0x90,
    0x9f, 0x90, 0xbf, 0xd0, 0x8f, 0x10, 0x80, 0x10, 0x86, 0x10, 0x80, 0x10, 0x80, 0x10, 0xff, 0xf0, 0xff, 0xf0
};
static struct iconpic arrows = { (char *)arrowPic, UP_X / 8, 194 - 10, 4, 9 };     /* (win.bot - 10) */

/* the selected entry one up or down (KEY_UP, KEY_DOWN), and saved: CP/M, the first, neither moves nor is passed.
   The list's own key moves its selection after it (scrolling if it must), then its rows are drawn again. */
static unsigned char ma, mb;

static void move(unsigned char k)
{
    pb_entry_t *p, *q;

    ma = pb_sel;
    mb = k == KEY_UP ? ma - 1 : ma + 1;
    if (!ma || !mb || mb >= PB_HEAD->count)
        return;
    p = PB_ENTRY(ma);
    q = PB_ENTRY(mb);
    memcpy(RXBUF, p, 160);              /* (RXBUF: free while the phone book is up, as for saving) */
    memcpy(p, q, 160);
    memcpy(q, RXBUF, 160);
    if (sess_entry == ma)               /* (the session's entry, where its options go) */
        sess_entry = mb;
    else if (sess_entry == mb)
        sess_entry = ma;
    ui_list_key(&list, k);
    pb_sel = list.sel;
    ui_list_draw(&list);
    pb_saved();
}

void pb_redraw(void)
{
    UseSystemFont();
    ui_rect(0, UI_MENU_H, 0, 319);      /* (the menu bar's row: the terminal's text was there) */
    SetPattern(0);
    Rectangle();
    ui_background();
    ui_window(&win, "FujiNet Terminal - Phone Book");
    PutString(CBOLDON, 0, 0);
    ui_text("Name", win.top + 22, area.left + 2);
    ui_text("Type", win.top + 22, COL_TYPE);
    ui_text("Host", win.top + 22, COL_HOST);
    PutString(CPLAINTEXT, 0, 0);
    HorizontalLine(0xff, area.top - 2, area.left, area.right);
    list.count = PB_HEAD->count;
    if (pb_sel >= list.count)
        pb_sel = 0;
    list.sel = pb_sel;
    ui_list_draw(&list);
    ui_status(&win, "");
    ui_text("Double click or RETURN connects", win.bot - 3, win.left + 8);
    ui_text("Move entry:", win.bot - 3, MOVE_X);
    BitmapUp(&arrows);
    ui_menu(&mainMenu);
    MouseUp();
}

void pb_show(void)
{
    area.top = win.top + 27;
    area.bot = win.bot - 14;
    area.left = win.left + 4;
    area.right = win.right - 4;
    ui_list_init(&list, &area);
    list.draw = row;
    list.picked = picked;
    list.opened = opened;
    pb_load();
    pb_redraw();
}

void pb_key(unsigned char k)
{
    if (k == (KEY_UP | 0x80) || k == (KEY_DOWN | 0x80)) {      /* OPTION+up, OPTION+down */
        move(k & 0x7f);
        return;
    }
    if (k == CR) {
        if (list.sel != 0xff) {
            pb_sel = list.sel;
            pb_action = PA_CONNECT;
        }
        return;
    }
    ui_list_key(&list, k);
    if (list.sel != 0xff)
        pb_sel = list.sel;
}

void pb_click(void)
{
    if (mouseData & 0x80)               /* (the button let go: not another click) */
        return;
    if (mouseYPos >= win.bot - 10 && mouseYPos <= win.bot - 2) {
        if (mouseXPos >= UP_X && mouseXPos < UP_X + ARROW_W)
            move(KEY_UP);
        else if (mouseXPos >= DOWN_X && mouseXPos < DOWN_X + ARROW_W)
            move(KEY_DOWN);
        return;
    }
    ui_list_click(&list);
}

/* ---------------------------------------------------------------- the menu */

static void mConnect(void)
{
    GotoFirstMenu();
    if (PB_HEAD->count)
        pb_action = PA_CONNECT;
}

/* (the entry dialog is record 3's: pbedit.c) */
static void mNew(void)
{
    GotoFirstMenu();
    if (PB_HEAD->count >= PB_MAX)
        ui_message("The phone book is full.", "");
    else
        pb_action = PA_NEW;
}

static void mEdit(void)
{
    GotoFirstMenu();
    pb_action = PA_EDIT;
}

static void mDelete(void)
{
    unsigned char n = PB_HEAD->count;
    GotoFirstMenu();
    if (!pb_sel) {
        ui_message("CP/M stays in the phone book", "(edit it instead).");
        return;
    }
    if (DlgBoxYesNo("Delete this entry?", PB_ENTRY(pb_sel)->name) != YES)
        return;
    memmove(PB_ENTRY(pb_sel), PB_ENTRY(pb_sel + 1), (n - pb_sel - 1) * 160);
    PB_HEAD->count = n - 1;
    pb_saved();
    pb_redraw();
}

static void mOptions(void)
{
    GotoFirstMenu();
    pb_action = PA_OPTIONS;
}

static void mQuick(void)
{
    GotoFirstMenu();
    pb_action = PA_QUICK;
}

/* (record 3's: crypt.c) */
static void mMaster(void)
{
    GotoFirstMenu();
    pb_action = PA_MASTER;
}

static void mForget(void)
{
    GotoFirstMenu();
    pb_action = PA_FORGET;
}

/* (record 3's: help.c) */
static void mKeys(void)
{
    GotoFirstMenu();
    pb_action = PA_KEYS;
}

static void mQuit(void)
{
    GotoFirstMenu();
    pb_action = PA_QUIT;
}

/* ---------------------------------------------------------------- connecting */

char pb_newpw[33], sess_plain[33];
unsigned char sess_saved, sess_nonce[4], sess_pw[32], pb_reload;

/* entry pb_sel made ready: url, name, kind, emul and opt; telnet's and TCP's auto-login; 0 cancelled. A saved password was
   opened by record 3 into sess_plain (wiped here), and is kept sealed for "send password". */
unsigned char pb_prepare(void)
{
    pb_entry_t *e = PB_ENTRY(pb_sel);
    unsigned char ok;

    strcpy(name, e->name);
    emul = e->emul;
    opt = e->opts;
    login_state = 0;
    sess_saved = 0;
    if (e->pwmode == PW_SAVED) {
        sess_saved = 1;
        memcpy(sess_nonce, e->nonce, 4);
        memcpy(sess_pw, e->pw, 32);
    }
    if ((e->kind == K_TELNET || e->kind == K_TCP) && e->autologin) {
        strcpy(login_user, e->user);
        strcpy(login_pw, sess_plain);
        strcpy(login_prompt[0], e->prompt[0][0] ? e->prompt[0] : "ogin:");
        strcpy(login_prompt[1], e->prompt[1][0] ? e->prompt[1] : "assword:");
        if (e->pwmode == PW_ASK) {
            strcat(strcat(strcpy(line, "Password for "), e->user[0] ? e->user : e->host), ":");
            if (!ui_ask_password(line, login_pw, sizeof(login_pw) - 1))
                return 0;
        }
        login_state = 1;
    }
    ok = make_url(e->kind, e->host, e->user, e->pwmode == PW_NONE ? "" : e->pwmode == PW_SAVED ? sess_plain : 0);
    memset(sess_plain, 0, sizeof(sess_plain));
    return ok;
}
