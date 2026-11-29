/*
 * pngmediatype.h - format-specific tags for png.mediatype (V51).
 *
 * Tags ride on decode / write tag lists.  Never exposes libpng structures.
 */

#ifndef LIBRARIES_PNGMEDIATYPE_H
#define LIBRARIES_PNGMEDIATYPE_H

#ifndef UTILITY_TAGITEM_H
#include <utility/tagitem.h>
#endif

#define MTPNG_Dummy         (TAG_USER + 0x2900)

/* Encode (MTM_WRITE / mdi_Encode): zlib level 0..9 (default 6) */
#define MTPNG_ZLevel        (MTPNG_Dummy + 1)

/* Encode: keep unknown ancillary chunks (BOOL) — reserved */
#define MTPNG_KeepChunks    (MTPNG_Dummy + 2)

#endif /* LIBRARIES_PNGMEDIATYPE_H */
