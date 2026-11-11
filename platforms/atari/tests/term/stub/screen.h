/* the PC harness: screen.s (host.c's stand-ins draw nothing) */
extern unsigned char scr_row, scr_col, scr_attr, scr_top, scr_bot, scr_count, scr_dlmode;
extern unsigned scr_frames;
extern const unsigned char vt_gfx[];
void scr_putc(unsigned char g);
void scr_clrrow(unsigned char r);
void scr_scroll(void);
void scr_rscroll(void);
void scr_color(unsigned char bg, unsigned char fg);
