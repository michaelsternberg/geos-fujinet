/*
 * FujiNet for GEOS on the Atari (geos-atari with a FujiNet-capable SIO driver, DRIVE=siodrv_big_atari)
 */

#ifndef PLATFORM_H
#define PLATFORM_H

#define FN_PLATFORM     "atari"

/* SIO device IDs */
#define FN_DEV_FUJI     0x70
#define FN_DEV_NET      0x71

/* GEOS on the Atari keeps the screen's back buffer in expanded RAM (geos-atari README-Atari.md, "Memory"), so
   the C64's back buffer area $6000-$7FFF is free for programs: the apps' downloads go there */
#define FREE_RAM ((char *)0x6000)
#define FREE_RAM_SIZE 0x1c00
/* the screen's pixel aspect (width / height x 1000), for pictures that keep their proportions (common/article.c):
   the Atari's 320-pixel mode, from GTIA's PAL register ($D014: bits 1-3 clear on a PAL machine). NTSC: 7.16MHz
   pixels on 240 lines, 6/7 as wide as high; PAL: 7.09MHz on 288 lines, a little wider than high */
#define PIXEL_ASPECT ((*(volatile unsigned char *)0xD014 & 0x0E) ? 857 : 1040)

/* the screen's row y in memory (geos-atari's front buffer at $A000: 40 bytes a row, one after another, from 56
   bytes in), for moving rows of it at once; GEOS's back buffer (in extended memory) is ImprintRectangle's */
#define SCREEN_ROW(y) ((char *)0xa038 + (unsigned)(y) * 40)

/* and Headlines' and Weather's font for their language (font.c), at its end */
#define FONT_RAM ((char *)0x7c00)
#define FONT_RAM_SIZE 0x400

#endif
