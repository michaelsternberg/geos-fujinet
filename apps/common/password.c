/*
 * FujiNet for GEOS: a password dialog box, its characters shown as asterisks unless "Show password" is checked
 * (WiFi Setup's, the FujiNet Terminal's)
 */

#include <geos.h>
#include <string.h>
#include "ui.h"

#define DB_TOP DEF_DB_TOP               /* the standard dialog box's place */
#define DB_LEFT DEF_DB_LEFT
#define FIELD_TOP (DB_TOP + 25)         /* the field, under the prompt */
#define FIELD_BOT (DB_TOP + 38)
#define FIELD_LEFT (DB_LEFT + 16)
#define FIELD_RIGHT (DB_LEFT + 175)
#define BOX_TOP (DB_TOP + 47)           /* the checkbox, and "Show password" right of it */
#define BOX_LEFT (DB_LEFT + 16)
static unsigned char passLen, passMax, showPass;
static char *pass;
static char line[48];
static struct window r;
static struct pixel prompt;
static void passDraw(void);
static void passKey(void);
static void passClick(void);

static const dlgBoxStr passDialog = {
    DB_DEFPOS(1),
    DB_TXTSTR(TXT_LN_X, TXT_LN_1_Y, line),
    DB_USRROUT(passDraw),
    DB_OPVEC(passClick),
    DB_ICON(OK, DBI_X_0, DBI_Y_2),
    DB_ICON(CANCEL, DBI_X_2, DBI_Y_2),
    DB_END
};

static void frame(unsigned char top, unsigned char bot, unsigned left, unsigned right, unsigned char clear)
{
    r.top = top;
    r.bot = bot;
    r.left = left;
    r.right = right;
    InitDrawWindow(&r);
    if (clear) {
        SetPattern(0);
        Rectangle();
    }
    FrameRectangle(0xff);
}

/* the field: the password (or as many asterisks), its end if it doesn't fit, and the text cursor after it */
static void passField(void)
{
    static char shown[UI_PASS_MAX + 1];
    unsigned char i, from = 0;
    unsigned w;

    PromptOff();
    frame(FIELD_TOP, FIELD_BOT, FIELD_LEFT, FIELD_RIGHT, 1);
    for (i = 0; i < passLen; ++i)
        shown[i] = showPass ? pass[i] : '*';
    shown[passLen] = 0;
    while ((w = ui_width(shown + from)) > FIELD_RIGHT - FIELD_LEFT - 8)
        ++from;
    UseSystemFont();
    PutString(shown + from, FIELD_TOP + 9, FIELD_LEFT + 3);
    prompt.x = FIELD_LEFT + 3 + w;
    prompt.y = FIELD_TOP + 2;
    InitTextPrompt(9);
    PromptOn(&prompt);
}

static void passBox(void)
{
    frame(BOX_TOP, BOX_TOP + 6, BOX_LEFT, BOX_LEFT + 6, 1);
    if (showPass) {
        r.top = BOX_TOP + 2;
        r.bot = BOX_TOP + 4;
        r.left = BOX_LEFT + 2;
        r.right = BOX_LEFT + 4;
        InitDrawWindow(&r);
        SetPattern(1);
        Rectangle();
    }
}

/* the dialog is drawn: the field and the checkbox, and the keyboard is ours */
static void passDraw(void)
{
    UseSystemFont();
    PutString("Show password", BOX_TOP + 6, BOX_LEFT + 12);
    passBox();
    passField();
    keyVector = passKey;
}

/* no locals on the C stack here: RETURN ends the dialog with RstrFrmDialogue, which doesn't come back, so they would
   never be taken off it again (and the caller's locals, keyVector's copy among them, read a byte off) */
static char k;

static void passKey(void)
{
    k = keyData;
    if (k == CR) {
        PromptOff();
        sysDBData = OK;
        RstrFrmDialogue();
        return;
    }
    if ((k == KEY_DELETE || k == BACKSPACE) && passLen) {
        pass[--passLen] = 0;
    } else if (k >= ' ' && k < 0x7f && passLen < passMax) {
        pass[passLen++] = k;
        pass[passLen] = 0;
    } else {
        return;
    }
    passField();
}

/* a click that isn't on OK or Cancel: on the checkbox or its words, the password shown or hidden */
static void passClick(void)
{
    if (mouseData & 0x80)
        return;
    if (mouseYPos >= BOX_TOP - 1 && mouseYPos <= BOX_TOP + 7 && mouseXPos >= BOX_LEFT - 1
        && mouseXPos <= BOX_LEFT + 12 + ui_width("Show password")) {
        showPass ^= 1;
        passBox();
        passField();
    }
}

unsigned char ui_ask_password(const char *prompt, char *buf, unsigned char len)
{
    unsigned char rc;
    void_func keys = keyVector;         /* the program's own, back afterwards */
    strncpy(line, prompt, sizeof(line) - 1);
    pass = buf;
    if (len > UI_PASS_MAX)
        len = UI_PASS_MAX;
    passLen = strlen(buf);
    passMax = len;
    showPass = 0;
    rc = DoDlgBox(&passDialog);
    PromptOff();
    keyVector = keys;
    return rc == OK;
}

