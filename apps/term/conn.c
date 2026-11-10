/*
 * FujiNet Terminal, record 1: connecting. What was typed in the connect dialog, made into a devicespec. (See term.h.)
 */

#include <geos.h>
#include <string.h>
#include <stdio.h>
#include "fujinet.h"
#include "term.h"

static char conn[64];                   /* what was typed last, offered again */
static char work[64];
static char pw[UI_PASS_MAX + 1];

/* What was typed: "cpm", "telnet host[:port]", "ssh [user@]host[:port]", "tcp host:port", or a devicespec "N:..."
   as it is. 0 if it isn't one of these, 0xff cancelled. */
static unsigned char make_url(void)
{
    char *conn = work;
    char *arg = strchr(conn, ' ');
    char *at;

    if (arg) {
        *arg++ = 0;
        while (*arg == ' ')
            ++arg;
    }
    if (!strcmp(conn, "cpm") || !strcmp(conn, "CPM")) {
        kind = K_CPM;
        strcpy(url, "N:CPM://");
        strcpy(name, "CP/M");
    } else if ((conn[0] == 'N' || conn[0] == 'n') && conn[1] == ':') {
        kind = K_URL;
        strcpy(url, conn);
        if (arg) {
            strcat(url, " ");
            strcat(url, arg);
        }
        strncpy(name, conn, sizeof(name) - 1);
    } else if (!arg || !*arg) {
        return 0;
    } else if (!strcmp(conn, "telnet")) {
        kind = K_TELNET;
        sprintf(url, strchr(arg, ':') ? "N:TELNET://%s/" : "N:TELNET://%s:23/", arg);
        sprintf(name, "telnet %s", arg);
    } else if (!strcmp(conn, "tcp")) {
        kind = K_TCP;
        sprintf(url, "N:TCP://%s/", arg);
        sprintf(name, "tcp %s", arg);
    } else if (!strcmp(conn, "ssh")) {
        kind = K_SSH;
        at = strchr(arg, '@');
        if (!at)
            return 0;
        *at = 0;
        /* the password: none, the SD card's key (/.ssh/id_ed25519) */
        pw[0] = 0;
        sprintf(line, "Password for %s:", arg);
        if (!ui_ask_password(line, pw, UI_PASS_MAX))
            return 0xff;
        /* term: the emulation's (ADM-3A until VT100 is done); always with a port: FujiNet's URL parser loses the host
           of user@host without one ("Hostname required") */
        sprintf(url, pw[0] ? "N:SSH://%s:%s@%s%s/?term=adm3a&cols=80&rows=24" : "N:SSH://%s%s@%s%s/?term=adm3a&cols=80&rows=24",
                arg, pw, at + 1, strchr(at + 1, ':') ? "" : ":22");
        memset(pw, 0, sizeof(pw));
        sprintf(name, "ssh %s@%s", arg, at + 1);
    } else {
        return 0;
    }
    return 1;
}

unsigned char conn_ask(void)
{
    static char typed[64];
    unsigned char r;

    strcpy(typed, conn);
    if (DlgBoxGetString(typed, sizeof(typed) - 1, "Connect to: cpm, telnet host,",
                        "ssh user@host, tcp host:port") == CANCEL)
        return 0;
    strcpy(conn, typed);
    strcpy(work, typed);
    r = make_url();
    if (r == 0xff)
        return 0;
    if (!r) {
        ui_message("Connect to what?", "e.g. ssh me@192.168.1.10");
        return 0;
    }
    return 1;
}
