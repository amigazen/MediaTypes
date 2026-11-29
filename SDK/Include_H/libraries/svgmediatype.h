/*
 * svgmediatype.h - format-specific tags for svg.mediatype (V51).
 *
 * Copyright (C) 2026 amigazen project.  BSD license.
 *
 * Decode is driven by the MTDecodeRequest: mdr_OutWidth / mdr_OutHeight
 * (0 = intrinsic size) select the raster size, so no tags are needed for
 * that.  The tag base is reserved for future SVG options (for example
 * text rendering or a background colour).  Unknown tags are ignored.
 */

#ifndef LIBRARIES_SVGMEDIATYPE_H
#define LIBRARIES_SVGMEDIATYPE_H

#ifndef UTILITY_TAGITEM_H
#include <utility/tagitem.h>
#endif

#define MTSVG_Dummy             (TAG_USER + 0x28A0)

#endif /* LIBRARIES_SVGMEDIATYPE_H */
