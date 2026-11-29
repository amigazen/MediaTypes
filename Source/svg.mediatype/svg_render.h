/*
 * svg_render.h - SVG rasterizer public API for svg.mediatype (V51).
 *
 * Copyright (C) 2026 amigazen project.  BSD license.
 *
 * Pure function: XML text in, packed R8G8B8 pixels out.  No BitMap,
 * Picasso96, or screen/pen dependencies.
 */

#ifndef SVG_RENDER_H
#define SVG_RENDER_H

#include <exec/types.h>

/*
 * SvgRasterizeRGB24 - parse and render an SVG document.
 *
 *   xml        Mutable buffer holding the SVG text.  XmlParse is
 *              destructive (it NUL-terminates names in place), so the
 *              buffer is modified.  It must stay valid for the duration
 *              of the call only; nothing refers to it afterwards.  A
 *              trailing NUL byte is not required.
 *   xml_len    Number of valid bytes in xml.  Input beyond 2 MB is
 *              ignored.
 *   prefer_w   Preferred output width in pixels, 0 = intrinsic.
 *   prefer_h   Preferred output height in pixels, 0 = intrinsic.
 *              If only one is set the other follows the intrinsic
 *              aspect ratio; if both are set the raster is exactly that
 *              box.  Results are clamped to 2048 pixels on a side
 *              (aspect preserved) and shrunk further when the free
 *              public RAM cannot hold the framebuffer.
 *   out_rgb    Receives the pixel buffer (R,G,B byte order, no alpha,
 *              rows top to bottom, background white).  Allocated with
 *              AllocVec(MEMF_PUBLIC); the caller releases it with
 *              FreeVec().  Set to NULL on failure.
 *   out_w/h    Receive the actual raster size.
 *   out_bpr    Receives the bytes per row (always out_w * 3).
 *
 * Returns MTERROR_OK (0) on success, otherwise MTERROR_PARAM_INVALID,
 * MTERROR_NO_MEMORY or MTERROR_INVALID_DATA (unparseable XML).
 */
LONG SvgRasterizeRGB24(
    UBYTE *xml,
    LONG xml_len,
    LONG prefer_w,
    LONG prefer_h,
    UBYTE **out_rgb,
    LONG *out_w,
    LONG *out_h,
    LONG *out_bpr);

#endif /* SVG_RENDER_H */
