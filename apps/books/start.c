/*
 * FujiNet Books, record 4 (books.h): what's done once, as the program starts. The shared settings ("FujiNet
 * Prefs", common/prefs.c, built into this record rather than record 0): only the apps' server is kept from them,
 * so record 0 has room for what all the screens share (the lists: common/uilist.c)
 */

#include <geos.h>
#include <string.h>
#include "prefs.h"
#include "books.h"

void books_start(void)
{
    prefs_load();
    strcpy(server, prefs.server);
}
