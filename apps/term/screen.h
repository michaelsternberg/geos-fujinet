/* FujiNet Terminal: the 80x25 text screen of 4x8 characters (screen.s) */
#ifndef SCREEN_H
#define SCREEN_H

extern unsigned char scr_row, scr_col, scr_attr, scr_top, scr_bot, scr_count;
extern unsigned scr_frames;
extern unsigned char scr_dlmode, scr_rowlo[25], scr_rowhi[25];
extern unsigned char scr_wide;          /* $80: 40 columns, the Atari's font (ATASCII); the status line 80 still */
extern const unsigned char vt_font[], vt_gfx[];
extern unsigned char vt_hi[512];       /* glyphs 128-255, two to a byte (mkvtfont.py) */

void __fastcall__ scr_putc(unsigned char glyph);
void __fastcall__ scr_clrrow(unsigned char row);
void scr_clear(void);
void scr_scroll(void);
void scr_rscroll(void);
void __fastcall__ scr_color(unsigned char bg, unsigned char fg);
unsigned char scr_open(void);
void scr_geosdl(void);
void scr_close(void);
void frames_on(void);
void frames_off(void);

#endif
