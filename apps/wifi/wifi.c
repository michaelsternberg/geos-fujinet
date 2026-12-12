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
    nets.sel = nfound ? 0 : 0xff;
    ui_list_draw(&nets);
    sprintf(line, "%u networks found", nfound);
    ui_status(&win, line);
}

static void connect(const char *ssid)
{
    unsigned char i, st;

    sprintf(line, "Password for %s:", ssid);
    pass[0] = 0;
    if (!ui_ask_password(line, pass, FN_PASS_LEN))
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
