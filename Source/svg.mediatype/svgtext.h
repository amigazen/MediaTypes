/*
 * svgtext.h - Optional ttengine.library text rendering for svg.mediatype.
 *
 * Copyright (C) 2026 amigazen project.  BSD license.
 *
 * Architecture
 * ------------
 *   - svg.mediatype paints everything into one chunky R8G8B8 buffer.
 *     <text> elements are RECORDED during the DOM walk by
 *     SvgTextAccumulate() and composited in one pass by
 *     SvgTextRenderRGB24() after all vector shapes have been painted,
 *     so text always lands on top of the vector layer.
 *
 *   - ttengine.library is OPTIONAL.  startup.c opens it with
 *     OpenLibrary() and stores the result in TTEngineBase; when it is
 *     NULL, SvgTextIsAvailable() is FALSE, SvgTextAccumulate() queues
 *     nothing and SvgTextRenderRGB24() returns FALSE immediately.  An
 *     SVG without its labels is still a useful picture.
 *
 *   - Text is rasterised with TT_GetPixmapA(), which yields an 8-bit
 *     coverage map (0 = no ink, 255 = full ink).  The coverage map is
 *     blended into the RGB24 buffer in the run's fill colour.  No
 *     RastPort drawing, BitMap or Screen is ever used for painting;
 *     the only RastPort is a zeroed stack structure that serves as the
 *     lookup key ttengine needs for TT_SetFont / TT_TextExtent /
 *     TT_GetAttrs.
 *
 *   - All run allocations come from the caller's exec memory pool and
 *     are released when that pool is deleted.
 */

#ifndef SVGTEXT_H
#define SVGTEXT_H

#include <exec/types.h>

struct XmlNode;

/* One accumulated text run: a single UTF-8 string at one baseline with
 * one font and one fill colour.  All pointers are pool owned.  `glyphs'
 * is the Unicode codepoint count, which is what ttengine wants as its
 * `count' argument (not the byte length). */
struct SvgTextRun
{  struct SvgTextRun *next;
   UBYTE *family;             /* primary family name (NUL-term)         */
   UBYTE *family2;            /* generic fallback family or NULL        */
   UBYTE *utf8;               /* entity-decoded UTF-8 (NUL-term)        */
   LONG   utf8len;            /* byte length of utf8                    */
   LONG   glyphs;             /* codepoint count                        */
   LONG   raster_x;           /* baseline left in raster pixels         */
   LONG   raster_y;           /* baseline in raster pixels              */
   LONG   pix_size;           /* TT_FontSize value (raster pixels)      */
   ULONG  rgb;                /* fill colour 0xRRGGBB                   */
   UBYTE  bold;
   UBYTE  italic;
   UBYTE  anchor;             /* SVGT_ANCHOR_*                          */
   UBYTE  pad;
};

struct SvgTextList
{  struct SvgTextRun *head;
   struct SvgTextRun *tail;
   long count;
};

/* SVG `text-anchor' values.  Default per spec is start. */
#define SVGT_ANCHOR_START   0
#define SVGT_ANCHOR_MIDDLE  1
#define SVGT_ANCHOR_END     2

/* Opened by startup.c (OpenLibrary "ttengine.library", 5); NULL when
 * the library is not installed.  Defined in svgtext.c. */
extern struct Library *TTEngineBase;

/* Clear head/tail/count.  No allocation. */
extern void SvgTextListInit(struct SvgTextList *list);

/* TRUE iff TTEngineBase is non-NULL. */
extern BOOL SvgTextIsAvailable(void);

/* Parse one <text> element (and its <tspan>/<textPath>/<a> children)
 * and append a SvgTextRun to `list'.
 *
 *   pool       exec pool for all allocations
 *   node       the <text> element
 *   M          six 16.16 LONGs (a,b,c,d,e,f) of the current CTM:
 *              (x,y) -> (a*x + c*y + e, b*x + d*y + f)
 *   fillrgb    cascaded fill colour 0xRRGGBB
 *   fillvalid  FALSE = fill disabled, nothing is queued
 *
 * Honoured: x, y (first value), font-family, font-size, font-weight,
 * font-style, text-anchor, font shorthand, and style="..." overrides.
 * Per-tspan positioning and styling are not honoured: the whole element
 * becomes one run at the parent's x/y.  Does nothing when ttengine is
 * unavailable or the element has no text. */
extern void SvgTextAccumulate(APTR pool, struct SvgTextList *list,
   struct XmlNode *node, const LONG *M,
   ULONG fillrgb, BOOL fillvalid);

/* Composite every run in `list' into the RGB24 buffer `rgb' (R,G,B byte
 * order, `bpr' bytes per row, `width' x `height' pixels).  Runs that
 * fall outside the buffer are clipped.  Returns TRUE when at least one
 * run was drawn; FALSE when ttengine is unavailable, the buffer or list
 * is empty, or no run could be rendered. */
extern BOOL SvgTextRenderRGB24(UBYTE *rgb, LONG width, LONG height,
   LONG bpr, struct SvgTextList *list);

#endif
