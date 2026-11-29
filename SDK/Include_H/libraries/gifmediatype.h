/*
 * gifmediatype.h - format-specific tags for gif.mediatype (V51).
 *
 * Decode tags ride on mpic_Decode / SubmitMTJob. Unknown tags are ignored.
 * Encode is not implemented in the MVP (decode + first-frame display).
 */

#ifndef LIBRARIES_GIFMEDIATYPE_H
#define LIBRARIES_GIFMEDIATYPE_H

#ifndef UTILITY_TAGITEM_H
#include <utility/tagitem.h>
#endif

#define MTGIF_Dummy         (TAG_USER + 0x2880)

/* Decode: BOOL — if TRUE, stop after the first image descriptor (default). */
#define MTGIF_FirstFrameOnly (MTGIF_Dummy + 1)

#endif /* LIBRARIES_GIFMEDIATYPE_H */
