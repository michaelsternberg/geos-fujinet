/*
 * FujiNet for GEOS: a data file written whole (see datafile.h)
 */

#include <geos.h>
#include <string.h>
#include "datafile.h"

unsigned char save_data(const char *name, const char *cls, const unsigned char *icon, const void *from, unsigned len,
                        struct fileheader *hdr)
{
    DeleteFile((char *)name);
    memset(hdr, 0, sizeof(*hdr));
    hdr->n_block.track = (unsigned)name & 0xff;     /* (SaveFile's: the name's address) */
    hdr->n_block.sector = (unsigned)name >> 8;
    hdr->icon_desc[0] = 0x83;
    hdr->icon_desc[1] = 21;
    hdr->icon_desc[2] = 63 | 0x80;
    if (icon)
        memcpy(hdr->icon_pic, icon, sizeof(hdr->icon_pic));
    hdr->dostype = 0x83;
    hdr->type = DATA;
    hdr->structure = SEQUENTIAL;
    hdr->load_address = (unsigned)from;
    hdr->end_address = (unsigned)from + len;
    strcpy(hdr->class_name, cls);
    return SaveFile(0, hdr);
}
