/*
 * FujiNet Terminal, the feasibility test (docs/dev/terminal.md): the 4x8 font, the drawing and scrolling speed, the
 * colour keys, CTRL from POKEY, and a plain terminal on N: (CP/M, telnet, SSH)
 *
 * At the start: every glyph, then 1600 characters and 24 scrolls timed (frames in the status line, and in
 * 'result' for a memory dump). Then a key: c CP/M, t telnet (localhost:2323), s SSH (localhost:2222), q quit.
 * Connected, keys are sent and what comes back is shown as plain text (CR, LF, BS, TAB, BEL; ESC as a glyph).
 * OPTION+b/B, l/L, f/F, r: the colours. OPTION+q: disconnect.
 */

#include <geos.h>
#include <string.h>
#include "fujinet.h"
#include "screen.h"

#define KBCODE (*(volatile unsigned char *)0xd209)

/* for a memory dump: the frames for 1600 characters and for 24 scrolls, then the last key and its KBCODE */
struct { char tag[4]; unsigned draw, scroll; unsigned char key, kbcode, st, dl; } result = {"TRES"};

static unsigned char row, col, hue = 9, bglum = 10, fglum = 4;
static char line[81];

static void put(unsigned char c)
{
    scr_row = row;
    scr_col = col;
    scr_putc(c);
    if (++col == 80) {
        col = 0;
        if (++row == 24) {
            row = 23;
            scr_top = 0;
            scr_bot = 23;
            scr_scroll();
        }
    }
}

static void newline(void)
{
    if (++row == 24) {
        row = 23;
        scr_top = 0;
        scr_bot = 23;
        scr_scroll();
    }
}

static void term(unsigned char c)
{
    switch (c) {
    case 13: col = 0; break;
    case 10: newline(); break;
    case 8: if (col) --col; break;
    case 9: col = (col | 7) + 1; if (col > 79) col = 79; break;
    case 7: break;
    default:
        if (c >= 32 && c < 127)
            put(c);
        else if (c == 27)
            put(27);
    }
}

static void status(const char *s)
{
    unsigned char i;
    scr_attr = 1;
    scr_row = 24;
    for (i = 0; i < 80; ++i) {
        scr_col = i;
        scr_putc(*s ? *s++ : ' ');
    }
    scr_attr = 0;
}

static char *num(char *p, unsigned n)
{
    char d[6], k = 0;
    do { d[k++] = '0' + n % 10; n /= 10; } while (n);
    while (k) *p++ = d[--k];
    *p = 0;
    return p;
}

static char *hex(char *p, unsigned char n)
{
    static const char h[] = "0123456789ABCDEF";
    *p++ = h[n >> 4];
    *p++ = h[n & 15];
    *p = 0;
    return p;
}

static void colors(void)
{
    scr_color(hue << 4 | bglum, fglum);
}

/* the colour keys (OPTION+key: key | $80); 1 when it was one */
static unsigned char colorkey(unsigned char k)
{
    switch (k) {
    case 'b' | 0x80: hue = (hue + 1) & 15; break;
    case 'B' | 0x80: hue = (hue - 1) & 15; break;
    case 'l' | 0x80: bglum = (bglum + 2) & 15; break;
    case 'L' | 0x80: bglum = (bglum - 2) & 15; break;
    case 'f' | 0x80: fglum = (fglum + 2) & 15; break;
    case 'F' | 0x80: fglum = (fglum - 2) & 15; break;
    case 'r' | 0x80: hue = 9; bglum = 10; fglum = 4; break;
    default: return 0;
    }
    colors();
    return 1;
}

/* the Atari key code (POKEY KBCODE, bits 0-5) of a..z */
static const unsigned char letter_kbcode[26] = {
    0x3f, 0x15, 0x12, 0x3a, 0x2a, 0x38, 0x3d, 0x39, 0x0d, 0x01, 0x05, 0x00, 0x25,
    0x23, 0x08, 0x0a, 0x2f, 0x28, 0x3e, 0x2d, 0x0b, 0x10, 0x2e, 0x16, 0x2b, 0x17
};

/* a key with CTRL as POKEY saw it: GEOS gives CTRL+letter as the letter. KBCODE holds the last key pressed, with
   bit 7 CTRL: only when it is this letter's key (a key put in GEOS's queue otherwise isn't taken for CTRL) */
static unsigned char ctrl(unsigned char k)
{
    unsigned char kb = KBCODE;
    result.key = k;
    result.kbcode = kb;
    if ((kb & 0x80) && k >= 'a' && k <= 'z' && (kb & 0x3f) == letter_kbcode[k - 'a'])
        return k - 'a' + 1;
    return k;
}

static void show_key(unsigned char k)
{
    char *p = strcpy(line, " key $") + 6;
    p = hex(p, result.key);
    p = strcpy(p, " KBCODE $") + 9;
    p = hex(p, result.kbcode);
    p = strcpy(p, " sends $") + 8;
    hex(p, k);
    status(line);
}

static void session(const char *url)
{
    unsigned waiting, n;
    unsigned char connected, err, k, i;
    static char buf[256];

    status(url);
    result.st = n_open(url, N_READWRITE);
    if (result.st != FN_OK) {
        char *p = strcpy(line, " open failed: ") + 14;
        num(p, fn_error ? fn_error : result.st);
        status(line);
        return;
    }
    for (;;) {
        k = GetNextChar();
        if (k) {
            if (k == ('q' | 0x80))
                break;
            if (!colorkey(k)) {
                k = ctrl(k);
                if (k == KEY_LEFT) k = 8;
                show_key(k);
                if (k < 0x80) {
                    buf[0] = k == 13 ? 13 : k;
                    n_write(buf, 1);
                }
            }
        }
        if (n_status(&waiting, &connected, &err) != FN_OK)
            break;
        if (waiting) {
            n = waiting > 255 ? 255 : waiting;
            if (n_read(buf, n) != FN_OK)
                break;
            for (i = 0; i < n; ++i)
                term(buf[i]);
        } else if (!connected || (err > 1 && err != N_EOF)) {
            char *p = strcpy(line, " closed, error ") + 15;
            num(p, err);
            status(line);
            n_close();
            return;
        }
    }
    n_close();
    status(" disconnected");
}

void main(void)
{
    unsigned char i, k;
    char *p;

    scr_clear();
    colors();
    for (i = 0; i < 134; ++i) {
        scr_row = i / 80;
        scr_col = i % 80;
        scr_putc(i);
    }
    /* VT100 line drawing (ESC ( 0) for ASCII 95-126, inverse and underline */
    for (i = 0; i < 32; ++i) {
        scr_row = 2;
        scr_col = i;
        scr_putc(vt_gfx[i]);
    }
    scr_row = 2;
    scr_attr = 1;
    for (i = 0; i < 10; ++i) { scr_col = 40 + i; scr_putc("Inverse 1"[i] ? "Inverse 1"[i] : ' '); }
    scr_attr = 2;
    for (i = 0; i < 10; ++i) { scr_col = 52 + i; scr_putc("Underline"[i] ? "Underline"[i] : ' '); }
    scr_attr = 0;

    result.dl = scr_open();
    frames_on();
    for (i = 0; i < 20; ++i) {
        unsigned char c, g = 33 + i;
        scr_row = i + 3;
        for (c = 0; c < 80; ++c) {
            scr_col = c;
            scr_putc(g);
            if (++g == 127)
                g = 33;
        }
    }
    result.draw = scr_frames;
    scr_frames = 0;
    scr_top = 3;
    scr_bot = 23;
    for (i = 0; i < 24; ++i) {
        scr_scroll();
        scr_row = 23;
        scr_col = 0;
        scr_putc('A' + i);
    }
    result.scroll = scr_frames;
    frames_off();
    scr_top = 3;
    scr_bot = 23;
    scr_rscroll();

    p = strcpy(line, " 1600 chars: ") + 13;
    p = num(p, result.draw);
    p = strcpy(p, " frames  24 scrolls: ") + 21;
    p = num(p, result.scroll);
    strcpy(p, " frames   c CP/M  t telnet  s SSH  q quit");
    status(line);
    row = 3;
    col = 0;

    for (;;) {
        k = GetNextChar();
        if (!k || colorkey(k))
            continue;
        if (k == 'q')
            break;
        if (k == 'z') {         /* the rows back in order, GEOS's display list (and the test's result again) */
            scr_close();
            result.dl = 2;
            continue;
        }
        if (k == 'c' || k == 't' || k == 's') {
            scr_top = 0;
            scr_bot = 23;
            for (i = 0; i < 24; ++i)
                scr_clrrow(i);
            row = col = 0;
            session(k == 'c' ? "N:CPM://" : k == 't' ? "N:TELNET://localhost:2323/" :
                    "N:SSH://michael@127.0.0.1:2222/?term=vt100&cols=80&rows=24");
        } else
            show_key(ctrl(k));
    }
    scr_close();
    scr_color(0x9a, 0x94);
    EnterDeskTop();
}
