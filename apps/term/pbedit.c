/*
 * FujiNet Terminal, record 3: the phone book's entry dialog. (See term.h, pb.c.)
 *
 * Name, type (clicked round: CP/M, telnet, SSH, TCP, devicespec), host[:port] (or the devicespec), user, the
 * password (asked when connecting, none: an SSH key, or saved: typed in a field shown as *s, encrypted with the
 * master password: crypt.c), and, for telnet and TCP, logging in automatically and the prompts it answers (the name's,
 * the password's: their ends, 8 characters; a longer one typed keeps its last 8). Type and Password are choices
 * in boxes with an arrow, clicked to go round. TAB and the arrows go between the text fields, RETURN is OK.
 */

#include <geos.h>
#include <string.h>
#include "fujinet.h"
#include "term.h"

static const char *const kinds[] = { "", "CP/M", "telnet", "SSH", "TCP", "devicespec" };

#define TOP 22
#define BOT 191
#define LEFT 24
#define RIGHT 295
#define ROW0 (TOP + 22)
#define ROW_H 15
#define FX (LEFT + 84)                  /* fields' left */
#define FRIGHT (RIGHT - 12)
/* the fields; the prompts share the last row (NROWS) */
enum { F_NAME, F_TYPE, F_HOST, F_USER, F_PW, F_PWTEXT, F_LOGIN, F_PUSER, F_PPW, NF };
#define NROWS F_PPW
#define PU_L (LEFT + 48)                /* the prompts' fields */
#define PU_R (LEFT + 126)
#define PP_L (LEFT + 190)
#define PP_R FRIGHT

static pb_entry_t ed;                   /* the entry as the dialog has it */
static unsigned char active;            /* the text field typed into: F_NAME, F_HOST, F_USER, F_PWTEXT */
static unsigned char was_saved;         /* the entry had a saved password already */
static struct pixel prompt;
static void edDraw(void);
static void edClick(void);
static void edKey(void);

static const dlgBoxStr edDialog = {
    DB_SETPOS(1, TOP, BOT, LEFT, RIGHT),
    DB_USRROUT(edDraw),
    DB_OPVEC(edClick),
    DB_ICON(OK, 1, BOT - TOP - 21),
    DB_ICON(CANCEL, (RIGHT - LEFT + 1) / 8 - 7, BOT - TOP - 21),
    DB_END
};

static const char *const labels[NROWS] = { "Name", "Type", "Host", "User", "Password", "", "", "" };
static const char *const pwmodes[] = { "asked when connecting", "none (or the SSH key)", "saved" };

/* telnet or TCP: logging in automatically (the prompts' text watched for, as typed; SSH logs in itself) */
static unsigned char loginKind(void)
{
    return ed.kind == K_TELNET || ed.kind == K_TCP;
}

static char *text(unsigned char f)
{
    return f == F_NAME ? ed.name : f == F_HOST ? ed.host : f == F_USER ? ed.user : f == F_PWTEXT ? pb_newpw
         : ed.prompt[f - F_PUSER];
}

static unsigned char textMax(unsigned char f)
{
    return f == F_NAME ? sizeof(ed.name) - 1 : f == F_HOST ? sizeof(ed.host) - 1 : f == F_USER ? sizeof(ed.user) - 1
         : f == F_PWTEXT ? 31 : 8;
}

static unsigned char isText(unsigned char f)
{
    return f == F_NAME || f == F_HOST || f == F_USER || (f == F_PWTEXT && ed.pwmode == PW_SAVED)
        || (f >= F_PUSER && loginKind());
}

/* the next text field (dir 1) or the one before (dir 0xff) */
static unsigned char nextText(unsigned char f, unsigned char dir)
{
    do
        f = (unsigned char)(f + dir + NF) % NF;
    while (!isText(f));
    return f;
}

static void field(unsigned char f)
{
    unsigned char y = ROW0 + (f == F_PPW ? F_PUSER : f) * ROW_H, from = 0;
    unsigned l = f == F_PUSER ? PU_L : f == F_PPW ? PP_L : FX, r = f == F_PUSER ? PU_R : FRIGHT;
    const char *s;
    unsigned w;

    UseSystemFont();
    if (f == F_PUSER) {                 /* the prompts' row: its labels (telnet), or nothing */
        if (active == F_PPW)
            PromptOff();
        ui_rect(y - 2, y + 9, LEFT + 10, FRIGHT);
        SetPattern(0);
        Rectangle();
        if (loginKind()) {
            PutString("User", y + 7, LEFT + 24);
            PutString("Password", y + 7, PU_R + 14);
            field(F_PPW);
        }
    }
    if (isText(f)) {
        if (f == active)
            PromptOff();
        ui_rect(y - 2, y + 9, l, r);
        SetPattern(0);
        Rectangle();
        s = text(f);
        if (f == F_PWTEXT) {            /* *s, or (saved) if it isn't being changed */
            memset(line, '*', strlen(s));
            line[strlen(s)] = 0;
            if (!*s && was_saved && f != active)
                strcpy(line, "(saved)");
            s = line;
        }
        while ((w = ui_width(s + from)) > r - l - 8)
            ++from;
        PutString((char *)s + from, y + 7, l + 3);
        ui_rect(y - 2, y + 9, l, r);    /* the frame after the text (a string paints its cells over a frame) */
        FrameRectangle(0xff);
        if (f == active) {
            prompt.x = l + 3 + w;
            prompt.y = y;
            InitTextPrompt(9);
            PromptOn(&prompt);
        }
        return;
    }
    if (f >= F_PUSER)                   /* (not telnet: the row was cleared) */
        return;
    if (f == F_TYPE || f == F_PW) {
        choice_box(y - 2, y + 9, FX, FRIGHT, f == F_TYPE ? kinds[ed.kind] : pwmodes[ed.pwmode]);
        return;
    }
    ui_rect(y - 2, y + 9, f == F_LOGIN ? LEFT + 10 : FX, FRIGHT);   /* (empty: a password not saved, not telnet) */
    SetPattern(0);
    Rectangle();
    if (f == F_LOGIN && loginKind()) {
        ui_checkbox(y, LEFT + 12, ed.autologin);
        PutString("Log in automatically, when these arrive:", y + 7, LEFT + 24);
    }
}

static void edDraw(void)
{
    unsigned char f;
    UseSystemFont();
    PutString(CBOLDON "Phone book entry" CPLAINTEXT, TOP + 12, LEFT + 12);
    for (f = 0; f < NROWS; ++f) {       /* (F_PUSER draws F_PPW) */
        PutString((char *)labels[f], ROW0 + f * ROW_H + 7, LEFT + 12);
        field(f);
    }
    keyVector = edKey;
}

static void activate(unsigned char f)
{
    unsigned char old = active;
    PromptOff();
    active = f;
    field(old);
    field(f);
}

/* no locals: RETURN ends the dialog with RstrFrmDialogue, which doesn't come back (password.c) */
static char k;
static char *t;

static void edKey(void)
{
    k = keyData;
    if (k == CR) {
        PromptOff();
        sysDBData = OK;
        RstrFrmDialogue();
        return;
    }
    if (k == TAB || k == KEY_DOWN) {
        activate(nextText(active, 1));
        return;
    }
    if (k == KEY_UP) {
        activate(nextText(active, 0xff));
        return;
    }
    t = text(active);
    if ((k == KEY_DELETE || k == BACKSPACE) && *t) {
        t[strlen(t) - 1] = 0;
    } else if (k >= ' ' && k < 0x7f) {
        if (strlen(t) >= textMax(active)) {
            if (active < F_PUSER)
                return;
            memmove(t, t + 1, 8);       /* a prompt: its last 8 characters kept */
        }
        t[strlen(t) + 1] = 0;
        t[strlen(t)] = k;
    } else {
        return;
    }
    field(active);
}

static void edClick(void)
{
    unsigned char f;

    if (mouseData & 0x80)
        return;
    if (mouseYPos < ROW0 - 2 || mouseYPos >= ROW0 - 2 + NROWS * ROW_H || mouseXPos < LEFT || mouseXPos > RIGHT)
        return;
    f = (mouseYPos - ROW0 + 2) / ROW_H;
    if (f == F_PUSER && mouseXPos > PU_R)
        f = F_PPW;
    if (isText(f)) {
        activate(f);
        return;
    }
    switch (f) {
    case F_TYPE:
        if (++ed.kind > K_URL)
            ed.kind = K_CPM;
        if (ed.kind <= K_TELNET)        /* (into CP/M: ADM-3A; out of it: VT100; between the others, as it was) */
            ed.emul = ed.kind == K_CPM ? E_ADM3A : E_VT100;
        if (active >= F_PUSER)          /* (telnet's and TCP's only, as the row) */
            activate(F_NAME);
        field(F_LOGIN);
        field(F_PUSER);
        break;
    case F_PW:
        if (++ed.pwmode > PW_SAVED)
            ed.pwmode = PW_ASK;
        if (active == F_PWTEXT)         /* (no longer a text field) */
            activate(F_NAME);
        field(F_PWTEXT);
        break;
    case F_LOGIN:
        if (loginKind())
            ed.autologin ^= 1;
        break;
    }
    field(f);
}

/* the dialog on ed: 1 if OK and what's in it will do */
static unsigned char edit(void)
{
    unsigned char rc;
    void_func keys = keyVector;

    active = F_NAME;
    for (;;) {
        rc = DoDlgBox(&edDialog);
        PromptOff();
        keyVector = keys;
        if (rc != OK)
            return 0;
        if (!ed.name[0])
            ui_message("An entry needs a name.", "");
        else if (ed.kind != K_CPM && !ed.host[0])
            ui_message("Which host?", ed.kind == K_URL ? "(a devicespec: N:...)" : "(host or host:port)");
        else if (ed.kind == K_SSH && !ed.user[0])
            ui_message("SSH needs a user name.", "");
        else if (ed.pwmode == PW_SAVED && !pb_newpw[0] && !was_saved)
            ui_message("Type the password to save.", "");
        else
            return 1;
    }
}

/* entry pb_sel edited, or a new one (pb_sel set to it): 1 if it changed (record 0 saves the phone book). A password
   typed to be saved is sealed here (the master password asked for, or set, first). */
unsigned char pb_edit(unsigned char new)
{
    unsigned char n = new ? PB_HEAD->count : pb_sel;

    if (new) {
        memset(&ed, 0, sizeof(ed));
        ed.kind = K_TELNET;
        ed.emul = E_VT100;
        ed.opts = opt_def;
    } else {
        ed = *PB_ENTRY(n);
    }
    if (!ed.prompt[0][0])               /* (shown as they'll be answered) */
        strcpy(ed.prompt[0], "ogin:");
    if (!ed.prompt[1][0])
        strcpy(ed.prompt[1], "assword:");
    was_saved = ed.pwmode == PW_SAVED;
    memset(pb_newpw, 0, sizeof(pb_newpw));
    if (!edit()) {
        memset(pb_newpw, 0, sizeof(pb_newpw));
        return 0;
    }
    if (ed.pwmode != PW_SAVED)          /* (no longer saved: wiped) */
        memset(ed.pw, 0, 32);
    else if (pb_newpw[0] && !pb_seal(&ed, pb_newpw)) {      /* a password typed: encrypted (crypt.c) */
        ed.pwmode = was_saved ? PW_SAVED : PW_ASK;
        ui_message("The password wasn't saved.", "");
    }
    memset(pb_newpw, 0, sizeof(pb_newpw));
    *PB_ENTRY(n) = ed;
    if (new) {
        PB_HEAD->count = n + 1;
        pb_sel = n;
    }
    return 1;
}
