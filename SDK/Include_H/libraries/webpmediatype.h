/*
 * webpmediatype.h - format-specific tags for webp.mediatype (V51).
 *
 * Decode tags ride on mpic_Decode / SubmitMTJob. Unknown tags are ignored.
 * Encode is not implemented in the MVP (decode + still-image display).
 */

#ifndef LIBRARIES_WEBPMEDIATYPE_H
#define LIBRARIES_WEBPMEDIATYPE_H

#ifndef UTILITY_TAGITEM_H
#include <utility/tagitem.h>
#endif

#define MTWEBP_Dummy            (TAG_USER + 0x2890)

/* Decode: BOOL — prefer speed (bypass_filtering / no_fancy_upsampling).
 * Default TRUE (browser-oriented). */
#define MTWEBP_FastDecode       (MTWEBP_Dummy + 1)

#endif /* LIBRARIES_WEBPMEDIATYPE_H */
