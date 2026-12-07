/*
 * FujiNet for GEOS: a request to the apps' server that failed, in a dialog box that names the server: a disk built
 * for another server (localhost, the emulator's) shows itself at once, where "Is WiFi set up?" sent people to
 * check a WiFi that was fine
 */

#include <geos.h>
#include <string.h>
#include "fujinet.h"
#include "ui.h"

#define TEXT_WIDTH (DEF_DB_RIGHT - DEF_DB_LEFT - TXT_LN_X - 8)

static char line1[48], line2[56], line3[40];

static const dlgBoxStr netDialog = {
    DB_DEFPOS(1),
    DB_TXTSTR(TXT_LN_X, TXT_LN_1_Y, line1),
    DB_TXTSTR(TXT_LN_X, TXT_LN_2_Y, line2),
    DB_TXTSTR(TXT_LN_X, TXT_LN_3_Y, line3),
    DB_ICON(OK, DBI_X_0, DBI_Y_2),
    DB_END
};

/* a line cut to the box's width, "..." at its end */
static void fit(char *s)
{
    unsigned char n = strlen(s);

    while (n > 4 && ui_width(s) > TEXT_WIDTH) {
        s[--n] = 0;
        s[n - 1] = s[n - 2] = s[n - 3] = '.';
    }
}

void ui_net_error(const char *what, const char *server)
{
    const char *p = strstr(server, "://");
    unsigned char n;

    strncpy(line1, what, sizeof(line1) - 1);
    /* the host and port: N:HTTPS://host:port/... */
    strcpy(line2, "Server: ");
    p = p ? p + 3 : server;
    for (n = 8; *p && *p != '/' && n < sizeof(line2) - 1; ++n)
        line2[n] = *p++;
    line2[n] = 0;
    strcpy(line3, ui_fn_reason());
    UseSystemFont();
    fit(line1);
    fit(line2);
    DoDlgBox(&netDialog);
}
