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
/* and Headlines' and Weather's font for their language (font.c), at its end */
#define FONT_RAM ((char *)0x7c00)
#define FONT_RAM_SIZE 0x400

#endif
