/*
 * The FujiNet Terminal's emulation (apps/term/emu.c) on a PC: record 0's screen copy and vt.s's emu_text as plain C
 * (no drawing), so a byte stream can be run through it and its screen copy compared with the Atari's (README.md).
 *
 *   build/emu OUTDIR FILE...    each FILE in turn (in 255-byte reads, as term.c does); after each, the screen copy
 *                               to OUTDIR/nNN.scr: 24 rows of 80 glyphs and 80 attributes, then the cursor's row,
 *                               column and wrap_next. ADM=1 in the environment: ADM-3A, not VT100; CS=1: VT100's
 *                               ANSI character set (IBM PC code page 437); OPTS=lf_cr,
 *                               strip,nowrap,flash,nobell: those options (term.h's opts_t) set
 *   build/emu --keypad          what each CX-85 key sends (keypad()), in VT100 numeric and application mode and
 *                               ADM-3A, the port values faked as the Altirra manual gives them
 *   build/emu --keys            what keys send (key_send()) with SELECT up and down, a few Polish letters loaded
 *                               (as lang.c would), and OPTION+C
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "term.h"

unsigned char FREE_RAM_[0x1c00], pokey_[16], trig1_ = 1, porta_, consol_ = 7;
unsigned char scr_row, scr_col, scr_attr, scr_top, scr_bot, scr_count, scr_dlmode;     /* (copy scrolling) */
unsigned scr_frames;
/* tools/mkvtfont.py's _vt_gfx: the glyphs for 95-126 in DEC line drawing */
const unsigned char vt_gfx[32] = {32, 6, 0, 128, 129, 130, 131, 7, 8, 132, 133, 3, 5, 17, 26, 19,
                                  15, 16, 20, 21, 25, 1, 4, 24, 23, 124, 9, 10, 11, 12, 13, 14};
unsigned char srow[ROWS], cur_r, cur_c, cur_attr, wrap_next, kind, emul = E_VT100, cursor_off;
unsigned char skipping, skip_caret, sh_row, sh_from, sh_to, emu_gfx, bell_len;
unsigned bell_at, skip_at;
opts_t opt = { OPTS_VERSION, 0, 0, 0, 0, 0, 0, 1, 0, 9, 10, 4 };     /* term.c's defaults */
char name[40], line[80];
unsigned char lang_n, lang_key[LANG_MAX];   /* (no language: lang.c is the Atari's) */
unsigned lang_cp[LANG_MAX];
unsigned char lang_437[LANG_MAX], charset;  /* (CS=1 in the environment: IBM PC code page 437, an ANSI BBS) */

char *utoa(unsigned v, char *s, int radix)
{
    sprintf(s, radix == 16 ? "%x" : "%u", v);
    return s;
}
void scr_putc(unsigned char g) { (void)g; }
void scr_clrrow(unsigned char r) { (void)r; }
void scr_scroll(void) {}
void scr_rscroll(void) {}
void sh_draw(void) {}
void draw_cell(unsigned char r, unsigned char c, unsigned char inv) { (void)r; (void)c; (void)inv; }
void cursor(unsigned char on) { (void)on; }
void scr_color(unsigned char bg, unsigned char fg) { (void)bg; (void)fg; }
unsigned char *chr_at(unsigned char r) { return SH_CHR + srow[r] * COLS; }
unsigned char *atr_at(unsigned char r) { return SH_ATR + srow[r] * COLS; }

void scroll_up(unsigned char t, unsigned char b)
{
    unsigned char s = srow[t], r;
    for (r = t; r < b; ++r)
        srow[r] = srow[r + 1];
    srow[b] = s;
    memset(chr_at(b), ' ', COLS);
    memset(atr_at(b), 0, COLS);
}

/* replies to the host: shown */
void tx(const unsigned char *p, unsigned char n)
{
    fprintf(stderr, "tx:");
    while (n--)
        fprintf(stderr, " %02x", *p++);
    fprintf(stderr, "\n");
}

/* SELECT+key: the language's letter as UTF-8; the key itself without SELECT; OPTION+C ^C (and skipping) */
static void keys_test(void)
{
    static const struct { unsigned char k, select; const char *what; } t[] = {
        { 'a', 0, "a" }, { 'a', 1, "SELECT+a (a-ogonek: c4 85)" }, { 'L', 1, "SELECT+L (L-stroke: c5 81)" },
        { 'q', 1, "SELECT+q (no letter: q)" }, { 'c' | 0x80, 0, "OPTION+c (^C, skipping)" },
        { 'C' | 0x80, 0, "OPTION+C (^C, skipping)" },
    };
    unsigned i;
    lang_key[0] = 'a'; lang_cp[0] = 0x105;
    lang_key[1] = 'L'; lang_cp[1] = 0x141;
    lang_n = 2;
    pokey_[9] = 0;                      /* (KBCODE: no CTRL, bit 7) */
    for (i = 0; i < sizeof(t) / sizeof(t[0]); ++i) {
        consol_ = t[i].select ? 5 : 7;  /* (SELECT: bit 1, 0 when down) */
        skipping = 0;
        fprintf(stderr, "%-28s ", t[i].what);
        key_send(t[i].k);
        if (skipping)
            fprintf(stderr, "%28s(skipping)\n", "");
    }
}

/* each CX-85 key pressed and let go: the four bits (Altirra manual table 19), ESCAPE with paddle B at 228 */
static void keypad_test(void)
{
    static const struct { const char *name; unsigned char bits, pot; } keys[] = {
        {"ESCAPE", 12, 228}, {"7", 5, 1}, {"8", 6, 1}, {"9", 7, 1}, {"-", 15, 1},
        {"NO", 4, 1}, {"4", 1, 1}, {"5", 2, 1}, {"6", 3, 1}, {"+/ENTER", 14, 1},
        {"DELETE", 0, 1}, {"1", 9, 1}, {"2", 10, 1}, {"3", 11, 1},
        {"YES", 8, 1}, {"0", 12, 1}, {".", 13, 1},
    };
    static const char *mode[] = {"VT100 numeric", "VT100 application (ESC =)", "ADM-3A"};
    unsigned m, i, f;
    for (m = 0; m < 3; ++m) {
        emul = m == 2 ? E_ADM3A : E_VT100;
        term_reset();
        if (m == 1)
            term_bytes((const unsigned char *)"\x1b=", 2);
        fprintf(stderr, "== %s\n", mode[m]);
        for (i = 0; i < sizeof(keys) / sizeof(keys[0]); ++i) {
            fprintf(stderr, "%-8s ", keys[i].name);
            porta_ = keys[i].bits << 4 | 0x0f;
            pokey_[3] = keys[i].pot;
            trig1_ = 0;
            for (f = 0; f < 4; ++f) {   /* held 4 frames: sent once */
                keypad();
                keypad();
                ++scr_frames;
            }
            trig1_ = 1;
            keypad();
        }
    }
}

/* vt.s */
unsigned char emu_text(const unsigned char *p, unsigned char n)
{
    unsigned char took = 0, c;
    if (wrap_next)
        return 0;
    while (took < n && p[took] >= 32 && p[took] < 127) {
        c = p[took];
        if (emu_gfx && c >= 95)
            c = vt_gfx[c - 95];
        chr_at(cur_r)[cur_c] = c;
        atr_at(cur_r)[cur_c] = cur_attr;
        ++took;
        if (cur_c == COLS - 1) {
            wrap_next = 1;
            break;
        }
        ++cur_c;
    }
    return took;
}

static void dump(FILE *o)
{
    unsigned r;
    for (r = 0; r < ROWS; ++r) {
        fwrite(chr_at(r), 1, COLS, o);
        fwrite(atr_at(r), 1, COLS, o);
    }
    fprintf(o, "%c%c%c", cur_r, cur_c, wrap_next);
}

int main(int argc, char **argv)
{
    static unsigned char buf[1 << 20];
    char path[4096];
    unsigned r;
    int a;

    if (argc == 2 && !strcmp(argv[1], "--keys")) {
        keys_test();
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--keypad")) {
        keypad_test();
        return 0;
    }
    if (argc < 3) {
        fprintf(stderr, "usage: emu OUTDIR FILE...\n");
        return 2;
    }
    for (r = 0; r < ROWS; ++r)
        srow[r] = r;
    memset(SH_CHR, ' ', COLS * ROWS);
    if (getenv("CS") && *getenv("CS") == '1')
        charset = CS_IBM;
    if (getenv("ADM") && *getenv("ADM") == '1')
        emul = E_ADM3A;
    if (getenv("OPTS")) {
        const char *o = getenv("OPTS");
        opt.lf_cr = strstr(o, "lf_cr") != 0;
        opt.strip = strstr(o, "strip") != 0;
        opt.wrap = strstr(o, "nowrap") == 0;
        opt.bell = strstr(o, "flash") ? 1 : strstr(o, "nobell") ? 2 : 0;
    }
    term_reset();
    for (a = 2; a < argc; ++a) {
        FILE *f = fopen(argv[a], "rb");
        size_t n, i;
        if (!f) {
            perror(argv[a]);
            return 1;
        }
        n = fread(buf, 1, sizeof(buf), f);
        fclose(f);
        for (i = 0; i < n; i += 255)
            term_bytes(buf + i, n - i > 255 ? 255 : n - i);
        snprintf(path, sizeof(path), "%s/n%02d.scr", argv[1], a - 2);
        f = fopen(path, "wb");
        if (!f) {
            perror(path);
            return 1;
        }
        dump(f);
        fclose(f);
    }
    return 0;
}
