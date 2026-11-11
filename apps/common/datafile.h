/*
 * FujiNet for GEOS: a data file written whole (prefs.c's FujiNet Prefs, the terminal's Phone Book and Terminal Prefs)
 */

#ifndef DATAFILE_H
#define DATAFILE_H

#include <geos.h>

/* the file name (replaced if it's there) written from len bytes at from: a GEOS data file of the class cls, with
   icon (63 bytes, 24x21; 0: none) as its picture. hdr: room for the header block while it's made. 0 written, or a
   GEOS error. */
unsigned char save_data(const char *name, const char *cls, const unsigned char *icon, const void *from, unsigned len,
                        struct fileheader *hdr);

#endif
