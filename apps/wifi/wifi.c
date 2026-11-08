/*
 * WiFi Setup for GEOS: scan for networks and connect FujiNet to one (as FujiNet's CONFIG does)
 *
 * FujiNet ($70): $FA status, $FD scan, $FC scan result, $FB set SSID (saved), $FE current SSID, $E8/$C4 config.
 */

#include <geos.h>
#include <string.h>
#include <stdio.h>
#include "fujinet.h"
#include "ui.h"

#define VERSION "1.1"
#define MAXNETS 24

static struct window win = { 20, 192, 8, 311 };
static struct window listArea;
static ui_list nets;
static fn_ssidinfo found[MAXNETS];
static unsigned char nfound;
static char row[48];
static fn_ssidconfig cfg;
static fn_adapter adapter;
static char pass[FN_PASS_LEN + 1];
static char line[80];

/* the password: a dialog box of its own, its characters shown as asterisks unless "Show password" is checked */
#define DB_TOP DEF_DB_TOP               /* the standard dialog box's place */
#define DB_LEFT DEF_DB_LEFT
#define FIELD_TOP (DB_TOP + 25)         /* the field, under the prompt */
#define FIELD_BOT (DB_TOP + 38)
#define FIELD_LEFT (DB_LEFT + 16)
#define FIELD_RIGHT (DB_LEFT + 175)
#define BOX_TOP (DB_TOP + 47)           /* the checkbox, and "Show password" right of it */
#define BOX_LEFT (DB_LEFT + 16)
static unsigned char passLen, passMax, showPass;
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
    static char shown[FN_PASS_LEN + 1];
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

static void passKey(void)
{
    char k = keyData;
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

/* the password into buf (len characters at most); 0 if cancelled */
static unsigned char askPass(char *buf, unsigned char len)
{
    unsigned char rc;
    void_func keys = keyVector;         /* the program's own, back afterwards */
    passLen = strlen(buf);
    passMax = len;
    showPass = 0;
    rc = DoDlgBox(&passDialog);
    PromptOff();
    keyVector = keys;
    return rc == OK;
}

static void menuInfo(void);
static void menuScan(void);
static void menuConnect(void);
static void menuOther(void);
static void menuQuit(void);

static struct menu geosMenu = {
    { 0, 0, 0, 0 }, 1 | VERTICAL,
    { { "WiFi Setup info", MENU_ACTION, menuInfo } }
};

static struct menu fileMenu = {
    { 0, 0, 0, 0 }, 4 | VERTICAL,
    {
        { "scan", MENU_ACTION, menuScan },
        { "connect...", MENU_ACTION, menuConnect },
        { "other network...", MENU_ACTION, menuOther },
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

static const char *quality(unsigned char rssi)
{
    signed char dbm = (signed char)rssi;
    if (dbm >= -55)
        return "excellent";
    if (dbm >= -67)
        return "good";
    if (dbm >= -75)
        return "fair";
    return "weak";
}

static const char *netItem(unsigned char n)
{
    sprintf(row, "%s  (%s)", found[n].ssid, quality(found[n].rssi));
    return row;
}

/* the status above the list: connected network and address */
static void showStatus(void)
{
    unsigned char st, ext;

    SetPattern(0);
    ui_clear(&win);
    st = fn_wifi_status();
    if (st == FN_WIFI_CONNECTED && fn_adapter_config(&adapter, &ext) == FN_OK) {
        sprintf(line, CBOLDON "Connected:" CPLAINTEXT " %s", adapter.ssid);
        ui_text_fit(line, win.top + 25, win.left + 8, win.right - win.left - 16);
        if (ext)
            sprintf(line, "Address: %s", adapter.sLocalIP);
        else
            sprintf(line, "Address: %u.%u.%u.%u", adapter.localIP[0], adapter.localIP[1], adapter.localIP[2],
                    adapter.localIP[3]);
        ui_text(line, win.top + 36, win.left + 8);
    } else if (st == 0) {
        ui_text(CBOLDON "FujiNet doesn't answer." CPLAINTEXT, win.top + 25, win.left + 8);
    } else {
        ui_text(CBOLDON "Not connected." CPLAINTEXT, win.top + 25, win.left + 8);
        ui_text("Pick a network below and connect.", win.top + 36, win.left + 8);
    }
    ui_text(CBOLDON "Networks" CPLAINTEXT, win.top + 52, win.left + 8);
    listArea.top = win.top + 56;
    listArea.bot = win.bot - 15;
    listArea.left = win.left + 8;
    listArea.right = win.right - 8;
    ui_list_draw(&nets);
    SetPattern(0);
    {
        static struct window f;
        f.top = listArea.top - 1;
        f.bot = listArea.bot + 1;
        f.left = listArea.left - 1;
        f.right = listArea.right + 1;
        InitDrawWindow(&f);
        FrameRectangle(0xff);
    }
}

static void scan(void)
{
    unsigned char n, i, j, k;
    fn_ssidinfo t;

    ui_status(&win, "Scanning for networks...");
    n = fn_scan();
    nfound = 0;
    if (n == 0xff) {
        ui_status(&win, "");
        ui_error("Can't scan for networks.");
        return;
    }
    for (i = 0; i < n && nfound < MAXNETS; ++i) {
        if (fn_scan_result(i, &t) != FN_OK || !t.ssid[0])
            continue;
        /* the same network from more access points: keep the strongest */
        for (j = 0; j < nfound; ++j)
            if (!strcmp(found[j].ssid, t.ssid))
                break;
        if (j < nfound) {
            if ((signed char)t.rssi > (signed char)found[j].rssi)
                found[j].rssi = t.rssi;
            continue;
        }
        /* strongest first */
        for (k = nfound; k > 0 && (signed char)found[k - 1].rssi < (signed char)t.rssi; --k)
            found[k] = found[k - 1];
        found[k] = t;
        ++nfound;
    }
    nets.count = nfound;
    nets.top = 0;
    nets.sel = 0xff;
    ui_list_draw(&nets);
    sprintf(line, "%u networks found", nfound);
    ui_status(&win, line);
}

static void connect(const char *ssid)
{
    unsigned char i, st;

    sprintf(line, "Password for %s:", ssid);
    pass[0] = 0;
    if (!askPass(pass, FN_PASS_LEN))
        return;
    memset(&cfg, 0, sizeof(cfg));
    strncpy(cfg.ssid, ssid, FN_SSID_LEN);
    strncpy(cfg.password, pass, FN_PASS_LEN);
    sprintf(line, "Connecting to %s...", ssid);
    ui_status(&win, line);
    if (fn_set_ssid(&cfg) != FN_OK) {
        /* FujiNet answers the command after trying: an error is a failed connection */
        showStatus();
        ui_status(&win, "");
        ui_message("Couldn't connect.", "Check the password and try again.");
        return;
    }
    for (i = 0, st = 0; i < 20; ++i) {
        st = fn_wifi_status();
        if (st == FN_WIFI_CONNECTED)
            break;
        Sleep(50);
    }
    showStatus();
    if (st == FN_WIFI_CONNECTED) {
        ui_status(&win, "Connected. FujiNet keeps this network.");
    } else {
        ui_status(&win, "");
        ui_message("Couldn't connect.", "Check the password and try again.");
    }
}

static void picked(unsigned char n)
{
    if (n != 0xff) {
        sprintf(line, "Double click to connect to %s", found[n].ssid);
        ui_status(&win, line);
    }
}

static void opened(unsigned char n)
{
    if (n != 0xff)
        connect(found[n].ssid);
}

static void otherPress(void)
{
    if (mouseData & 0x80)       /* released */
        return;
    ui_list_click(&nets);
}

static void keyPress(void)
{
    ui_list_key(&nets, keyData);
}

static void menuInfo(void)
{
    GotoFirstMenu();
    ui_about("WiFi Setup " VERSION, "Connects FujiNet to a network");
}

static void menuScan(void)
{
    GotoFirstMenu();
    scan();
}

static void menuConnect(void)
{
    GotoFirstMenu();
    if (nets.sel == 0xff) {
        ui_message("Pick a network in the list first,", "or use \"other network...\".");
        return;
    }
    connect(found[nets.sel].ssid);
}

static void menuOther(void)
{
    static char ssid[FN_SSID_LEN + 1];
    GotoFirstMenu();
    ssid[0] = 0;
    if (ui_ask("Network name (SSID):", ssid, FN_SSID_LEN) && ssid[0])
        connect(ssid);
}

static void menuQuit(void)
{
    EnterDeskTop();
}

void main(void)
{
    ui_background();
    ui_menu(&mainMenu);
    if (!fn_present()) {
        fn_error = FN_NODRIVER;
        ui_error("WiFi Setup talks to FujiNet through");
        EnterDeskTop();
    }
    ui_window(&win, "WiFi Setup");
    listArea.top = win.top + 56;
    listArea.bot = win.bot - 15;
    listArea.left = win.left + 8;
    listArea.right = win.right - 8;
    ui_list_init(&nets, &listArea);
    nets.item = netItem;
    nets.picked = picked;
    nets.opened = opened;
    showStatus();
    otherPressVec = otherPress;
    keyVector = keyPress;
    scan();
    MainLoop();     /* GEOS runs the app from here on (returning from main would leave to DeskTop) */
}
