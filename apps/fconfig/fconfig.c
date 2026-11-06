/*
 * FConfig for GEOS: FujiNet's network settings, as FujiNet's FCONFIG (fujinet-tools atari/fconfig) shows them
 *
 * One FujiNet command: $C4 (adapter config, extended), or $E8 on firmware without it.
 */

#include <geos.h>
#include <string.h>
#include <stdio.h>
#include "fujinet.h"
#include "ui.h"

#define VERSION "1.0"

static fn_adapter cfg;
static unsigned char extended;
static struct window win = { 28, 188, 16, 303 };
static char text[640];         /* the settings as lines, for the window and the text scrap */
static char ip[4][16];

static void menuInfo(void);
static void menuRefresh(void);
static void menuCopy(void);
static void menuQuit(void);

static struct menu geosMenu = {
    { 0, 0, 0, 0 }, 1 | VERTICAL,
    { { "FConfig info", MENU_ACTION, menuInfo } }
};

static struct menu fileMenu = {
    { 0, 0, 0, 0 }, 3 | VERTICAL,
    {
        { "refresh", MENU_ACTION, menuRefresh },
        { "copy to Text Scrap", MENU_ACTION, menuCopy },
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

static const char *dotted(char *out, const unsigned char *a)
{
    sprintf(out, "%u.%u.%u.%u", a[0], a[1], a[2], a[3]);
    return out;
}

static const char *hex6(char *out, const unsigned char *a)
{
    sprintf(out, "%02X:%02X:%02X:%02X:%02X:%02X", a[0], a[1], a[2], a[3], a[4], a[5]);
    return out;
}

static void add(const char *label, const char *value)
{
    unsigned l = strlen(text);
    if (l + strlen(label) + strlen(value) + 3 < sizeof(text))
        sprintf(text + l, "%s: %s\r", label, value);
}

static void show(void)
{
    static char mac[18], bssid[18];
    unsigned char st, y;
    const char *p, *q;
    static char line[80];

    ui_window(&win, "FujiNet Config");
    ui_status(&win, "Reading FujiNet...");
    st = fn_adapter_config(&cfg, &extended);
    ui_clear(&win);
    text[0] = 0;
    if (st != FN_OK) {
        ui_status(&win, "No answer from FujiNet");
        ui_error("Can't read FujiNet's settings.");
        return;
    }
    add("SSID", cfg.ssid);
    add("Hostname", cfg.hostname);
    add("IP Address", extended ? cfg.sLocalIP : dotted(ip[0], cfg.localIP));
    add("Gateway", extended ? cfg.sGateway : dotted(ip[1], cfg.gateway));
    add("DNS", extended ? cfg.sDnsIP : dotted(ip[2], cfg.dnsIP));
    add("Netmask", extended ? cfg.sNetmask : dotted(ip[3], cfg.netmask));
    add("MAC Address", extended ? cfg.sMacAddress : hex6(mac, cfg.macAddress));
    add("BSSID", extended ? cfg.sBssid : hex6(bssid, cfg.bssid));
    add("FConfig Version", VERSION " (GEOS)");
    add("Fuji Firmware", cfg.fn_version);

    /* label right aligned at x=120, value after it */
    y = win.top + 13 + 14;
    for (p = text; *p; p = q + 1) {
        q = strchr(p, '\r');
        memcpy(line, p, q - p);
        line[q - p] = 0;
        q = line + (strchr(line, ':') - line);
        *(char *)q = 0;
        ui_text(line, y, 128 - ui_width(line));
        ui_text(":", y, 128);
        ui_text_fit(q + 2, y, 136, win.right - 140);
        q = strchr(p, '\r');
        y += 14;
    }
}

static void menuInfo(void)
{
    GotoFirstMenu();
    ui_about("FConfig " VERSION, "FujiNet settings, for GEOS");
}

static void menuRefresh(void)
{
    GotoFirstMenu();
    show();
}

static void menuCopy(void)
{
    GotoFirstMenu();
    if (!text[0])
        return;
    if (ui_put_text_scrap(text, strlen(text)))
        ui_message("Can't write the Text Scrap.", "Is the disk full or write protected?");
    else
        ui_message("The settings are in the Text Scrap:", "paste them into geoWrite.");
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
        ui_error("FConfig talks to FujiNet through");
        EnterDeskTop();
    }
    show();
    MainLoop();     /* GEOS runs the app from here on (returning from main would leave to DeskTop) */
}
