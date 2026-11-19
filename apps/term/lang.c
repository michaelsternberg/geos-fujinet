/*
 * FujiNet Terminal, record 5: the file "Terminal Prefs" (the defaults for new phone book entries, and the language)
 * and the user's language.
 *
 * The language: Terminal Prefs' (the language menu: term.c's langMenu), or if that's "as Headlines, Weather" FujiNet
 * Prefs' lang ("lang=pl", as Headlines and Weather have it; looked for on the program's drive, then on the other one:
 * the apps' disk is usually drive A, a program being tried out drive B). Its letters (tools/mkvtlang.py from
 * font/lang.txt: build/vtlang.h) go into screen.s's font from glyph LANG_GLYPH on, and their code points and keys
 * into lang_cp and lang_key for emu.c: what arrives as UTF-8 is shown in them, and SELECT+key sends them. English,
 * or a language without letters of its own: none (lang_n 0), letters shown without their accents as before.
 *
 * The font's upper half (glyphs 128-255, screen.s's _vt_hi) is the session's character set's (font_load): for
 * UTF-8 hosts Ice-T's two-letter glyphs, Western Europe's letters and the language's, for an ANSI BBS (code page 437) Ice-T's IBM PC
 * glyphs (tools/mkvtfont.py: build/vthi.h). SELECT+key sends a letter in code page 437 then, or its plain letter
 * if it hasn't got it (lang_437).
 */

#include <geos.h>
#include <string.h>
#include "datafile.h"
#include "screen.h"
#include "term.h"
#include "vtlang.h"
#define VT_HI_FONT                      /* (the two sets: tools/mkvtfont.py) */
#include "vthi.h"
#include "termprefs_icon.h"             /* (build/icons: icons/termprefs.txt) */
#include "phonebook_icon.h"             /* (build/icons: icons/phonebook.txt) */

#define PREFS_NAME "Terminal Prefs"
#define PREFS_CLASS "FujiTerm Prefs V1.0"
#if LANG_TABLE_MAX > LANG_MAX || LANG_GLYPH + LANG_MAX > 192     /* (_vt_hi's high nibbles) */
#error the languages' letters don't fit the font
#endif
#if LANGS + 2 != LANG_CHOICES
#error term.h's LANG_CHOICES: "as Headlines, Weather", English and the languages
#endif

/* ---------------------------------------------------------------- Terminal Prefs */

/* the file: the default options (opts_t), then the language (2 characters; none in a file from before it was there:
   "as Headlines, Weather") */
static struct {
    opts_t o;
    char lang[2];
} file;

/* the file holds the defaults (opt_def) and the language as they are; 0 written, or a GEOS error */
unsigned char opts_save(void)
{
    file.o = opt_def;
    file.lang[0] = term_lang[0];
    file.lang[1] = term_lang[1];
    /* (the header made in RXBUF: no connection is being read meanwhile) */
    return save_data(PREFS_NAME, PREFS_CLASS, termprefs_icon, &file, sizeof(file), (struct fileheader *)RXBUF);
}

/* the file read: opt, term_lang (left as they are if there's none, or it's another version's) */
void opts_load(void)
{
    char *in = (char *)RXBUF;

    if (FindFile(PREFS_NAME) || ReadFile(&dirEntryBuf.n_block, in, 32))
        return;
    if (((opts_t *)in)->version != OPTS_VERSION)
        return;
    opt = *(opts_t *)in;
    if (r7 - (unsigned)in >= sizeof(file)) {    /* (r7: the end of what was read) */
        term_lang[0] = in[sizeof(opts_t)];
        term_lang[1] = in[sizeof(opts_t) + 1];
    }
}

/* ---------------------------------------------------------------- the language */

/* FujiNet Prefs read here: the screen copy's memory isn't free when the language menu reads it again (the file
   is a few hundred bytes: prefs.c) */
#pragma data-name (push, "OVERLAY5")
static char buf[402] = { 0 };
#pragma data-name (pop)

/* FujiNet Prefs read into buf + 1 on the current drive, ended with a 0; 1 if so */
static unsigned char read_prefs(void)
{
    if (FindFile("FujiNet Prefs") || ReadFile(&dirEntryBuf.n_block, buf + 1, sizeof(buf) - 2))
        return 0;
    *(char *)r7 = 0;
    return 1;
}

/* FujiNet Prefs' language (2 characters), "" if there's none: on the program's drive, or else the other one */
static const char *prefs_lang(void)
{
    static const char key[] = "\rlang=";
    unsigned char ok, home = curDrive, other = curDrive ^ 1;   /* (8 and 9: drives A and B) */
    char *p;

    buf[0] = '\r';                      /* (so that lang= on the first line is found too) */
    if (!read_prefs()) {
        if (other < 8 || other > 11 || !((unsigned char *)0x848e)[other - 8])     /* (driveType: no such drive) */
            return "";
        SetDevice(other);
        ok = !OpenDisk() && read_prefs();
        SetDevice(home);                /* (the program's drive again: its records are read from it) */
        OpenDisk();
        if (!ok)
            return "";
    }
    p = strstr(buf, key);
    return p ? p + sizeof(key) - 1 : "";
}

/* the language menu's items, the language chosen marked with a * (as Headlines' menus) */
static void marks(void)
{
    unsigned char i;
    const char *name;

    for (i = 0; i < LANG_CHOICES; ++i) {
        name = i == 0 ? "as Headlines, Weather" : i == 1 ? "English" : lang_menu[i - 2];
        lang_names[i][0] = 0;
        if (i == 0 ? !term_lang[0]
            : i == 1 ? term_lang[0] == 'e' && term_lang[1] == 'n'
            : term_lang[0] == lang_codes[(i - 2) * 2] && term_lang[1] == lang_codes[(i - 2) * 2 + 1])
            strcpy(lang_names[i], "*");
        strcat(lang_names[i], name);
    }
}

unsigned char lang_437[LANG_MAX];
static unsigned char lang_at;           /* the language's first letter in the tables (FARBSS: kept) */

/* the font's upper half for the session's character set (VT100's: the others have UTF-8's) */
void font_load(void)
{
    unsigned char i, r, *p;

    font_cs = emul == E_VT100 ? charset : CS_UTF8;
    if (font_cs == CS_IBM) {
        memcpy(vt_hi, vt_ibm, sizeof(vt_ibm));
        return;
    }
    memcpy(vt_hi, vt_intl, sizeof(vt_intl));
    for (i = 0; i < lang_n; ++i) {      /* (their glyphs in the high nibbles of pairs 8 on: 136-165; the low ones */
        p = vt_hi + (LANG_GLYPH - 128 + i) * 8;     /* Western Europe's letters) */
        for (r = 0; r < 8; ++r)
            p[r] = (p[r] & 0x0f) | (lang_glyphs[lang_at + i][r] & 0xf0);
    }
}

/* the language (Terminal Prefs', or FujiNet Prefs') and its letters into the tables and the font; the menu marked */
void lang_load(void)
{
    const char *code = term_lang[0] ? term_lang : prefs_lang();
    unsigned char i, n, l, at = 0;

    lang_n = 0;
    for (l = 0; lang_codes[l * 2]; at += lang_counts[l++]) {    /* (at: its first letter in the tables) */
        if (code[0] != lang_codes[l * 2] || code[1] != lang_codes[l * 2 + 1])
            continue;
        n = lang_counts[l];
        for (i = 0; i < n; ++i) {
            lang_key[i] = lang_keys[at + i];
            lang_cp[i] = lang_cps[at + i];
            lang_437[i] = lang_437s[at + i];
        }
        lang_at = at;
        lang_n = n;
        break;
    }
    font_load();
    marks();
}

/* the language menu's item n chosen: kept in Terminal Prefs, its letters loaded */
void lang_set(unsigned char n)
{
    term_lang[0] = term_lang[1] = 0;
    if (n == 1) {
        term_lang[0] = 'e';
        term_lang[1] = 'n';
    } else if (n > 1) {
        term_lang[0] = lang_codes[(n - 2) * 2];
        term_lang[1] = lang_codes[(n - 2) * 2 + 1];
    }
    lang_load();
    if (opts_save())
        ui_message("Couldn't save the language", "on the disk.");
}

/* the phone book saved (record 1 asks, pb_saved: save_data is in this record); its header made in RXBUF (the
   phone book ends before it) */
void pb_store(void)
{
    if (save_data(PB_NAME, PB_CLASS, phonebook_icon, PB_HEAD, 160 * (PB_HEAD->count + 1), (struct fileheader *)RXBUF))
        ui_message("Couldn't save the phone book", "on the disk.");
}
