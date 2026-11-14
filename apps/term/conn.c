/*
 * FujiNet Terminal, record 1: connecting. What was typed in the connect dialog, or a phone book entry (pb.c), made
 * into a devicespec. (See term.h.)
 */

#include <geos.h>
#include <string.h>
#include "fujinet.h"
#include "term.h"

static char conn[64];                   /* what was typed last, offered again */
static char work[64];
static char pw[UI_PASS_MAX + 1];

/* a connection's devicespec into url, kind set: K_URL's host is the devicespec, K_SSH's user and password are in it
   (pw 0: asked for, "": none, the SD card's key /.ssh/id_ed25519). 0 if the password dialog was cancelled. */
unsigned char make_url(unsigned char k, const char *host, const char *user, const char *password)
{
    kind = k;
    switch (k) {
    case K_CPM:
        strcpy(url, "N:CPM://");
        break;
    case K_URL:
        strcpy(url, host);
        break;
    case K_TELNET:
        strcat(strcat(strcpy(url, "N:TELNET://"), host), strchr(host, ':') ? "/" : ":23/");
        break;
    case K_TCP:
        strcat(strcat(strcpy(url, "N:TCP://"), host), "/");
        break;
    case K_SSH:
        if (password) {
            strncpy(pw, password, UI_PASS_MAX);
        } else {
            pw[0] = 0;
            strcat(strcat(strcpy(line, "Password for "), user), ":");
            if (!ui_ask_password(line, pw, UI_PASS_MAX))
                return 0;
        }
        /* always with a port: FujiNet's URL parser loses the host of user@host without one ("Hostname required") */
        strcat(strcpy(url, "N:SSH://"), user);
        if (pw[0])
            strcat(strcat(url, ":"), pw);
        strcat(strcat(strcat(url, "@"), host), strchr(host, ':') ? "/" : ":22/");
        strcat(url, "?term=vt100&cols=80&rows=24");
        memset(pw, 0, sizeof(pw));
        break;
    }
    return 1;
}

/* What was typed: "cpm", "telnet host[:port]", "ssh user@host[:port]", "tcp host:port", or a devicespec "N:..."
   as it is. 0 if it isn't one of these, 0xff cancelled. */
static unsigned char parse(void)
{
    char *conn = work;
    char *sp = strchr(conn, ' '), *arg = sp;
    char *at;

    if (arg) {
        *arg++ = 0;
        while (*arg == ' ')
            ++arg;
    }
    emul = E_VT100;
    charset = CS_UTF8;
    if (!strcmp(conn, "cpm") || !strcmp(conn, "CPM")) {
        emul = E_ADM3A;
        strcpy(name, "CP/M");
        return make_url(K_CPM, 0, 0, 0);
    }
    if ((conn[0] == 'N' || conn[0] == 'n') && conn[1] == ':') {
        strncpy(name, conn, sizeof(name) - 1);
        if (sp)
            *sp = ' ';                  /* (the devicespec as typed) */
        return make_url(K_URL, conn, 0, 0);
    }
    if (!arg || !*arg)
        return 0;
    if (!strcmp(conn, "telnet")) {
        strcat(strcpy(name, "telnet "), arg);
        return make_url(K_TELNET, arg, 0, 0);
    }
    if (!strcmp(conn, "tcp")) {
        strcat(strcpy(name, "tcp "), arg);
        return make_url(K_TCP, arg, 0, 0);
    }
    if (!strcmp(conn, "ssh")) {
        at = strchr(arg, '@');
        if (!at)
            return 0;
        *at = 0;
        strcat(strcat(strcat(strcpy(name, "ssh "), arg), "@"), at + 1);
        return make_url(K_SSH, at + 1, arg, 0) ? 1 : 0xff;
    }
    return 0;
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
    r = parse();
    if (r == 0xff)
        return 0;
    if (!r) {
        ui_message("Connect to what?", "e.g. ssh me@192.168.1.10");
        return 0;
    }
    return 1;
}
