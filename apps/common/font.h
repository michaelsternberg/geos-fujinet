/*
 * FujiNet for GEOS: Headlines' and Weather's letters with accents. A GEOS font has room for 31 characters more than
 * ASCII (codes 128-158), so there's a font a language: the records of "FujiNet Fonts" on the disk
 * (tools/mkfont.py), in the order of the server's languages (en de fr es it pl cs). With it the server sends
 * those letters as its codes (charset=geos1, server/geosnet/charset.py); without it the system font and ASCII.
 */

#ifndef FONT_H
#define FONT_H

/* the language's font (prefs.lang's) for the text from now on, or the system font: 1 if it was loaded */
unsigned char font_lang(const char *lang);

#endif
