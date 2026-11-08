/*
 * FujiNet for GEOS: text to the Text Scrap (ui.h's ui_put_text_scrap), for geoWrite to paste. On its own, linked
 * only into the programs that use it (apps/Makefile, SCRAP_APPS): its 1K buffer would take memory from the others.
 */

#include <geos.h>
#include <string.h>
#include "ui.h"

/* text scrap: "Text  Scrap", class "Text  Scrap V1.1", a length word then the text */

static struct fileheader scraphdr;
static const char scrapName[] = "Text  Scrap";

unsigned char ui_put_text_scrap(const char *text, unsigned len)
{
    static char data[1024];
    unsigned n = len < sizeof(data) - 6 ? len : sizeof(data) - 6;

    /* the text starts with the font: NEWCARDSET, system font (ID 0, 9 point), plain */
    data[0] = (n + 4) & 0xff;
    data[1] = (n + 4) >> 8;
    data[2] = NEWCARDSET;
    data[3] = 9;
    data[4] = 0;
    data[5] = 0;
    memcpy(data + 6, text, n);
    DeleteFile(scrapName);
    memset(&scraphdr, 0, sizeof(scraphdr));
    scraphdr.n_block.track = (unsigned)scrapName & 0xff;
    scraphdr.n_block.sector = (unsigned)scrapName >> 8;
    scraphdr.icon_desc[0] = 0x83;
    scraphdr.icon_desc[1] = 21;
    scraphdr.icon_desc[2] = 63 | 0x80;
    scraphdr.dostype = 0x83;
    scraphdr.type = SYSTEM;
    scraphdr.structure = SEQUENTIAL;
    scraphdr.load_address = (unsigned)data;
    scraphdr.end_address = (unsigned)data + n + 6;
    strcpy(scraphdr.class_name, "Text  Scrap V1.1");
    return SaveFile(0, &scraphdr);
}
