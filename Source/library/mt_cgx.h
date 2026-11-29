/*
 * mt_cgx.h - optional cybergraphics.library helpers for deep RTG blit.
 *
 * CyberGfxBase may be NULL (classic AGA / no CGX). Callers must tolerate
 * that; never treat CGX as required for mediatypes.library open.
 */

#ifndef MEDIATYPES_MT_CGX_H
#define MEDIATYPES_MT_CGX_H

#include <exec/types.h>
#include <graphics/gfx.h>
#include <graphics/rastport.h>
#include <libraries/mtimage.h>

struct MediaTypesLib;

/*
 * Soft-open / close. Open is lazy (first deep blit); never call from
 * L_OpenLibs — optional and must not block mediatypes / AWeb startup.
 */
LONG MTCgxOpen(void);
VOID MTCgxClose(void);

/* TRUE when CyberGfxBase is open and bm is a CyberGraphX bitmap. */
LONG MTCgxIsCyberBitMap(struct BitMap *bm);

/*
 * Blit MTImage master (RGB24 / RGBA32 / ARGB32) into rp.
 * Returns TRUE if the CGX path handled the blit; FALSE → classic remap.
 * Caller holds img->mti_Lock; src already clipped to ready rows.
 */
LONG MTCgxDrawImage(struct RastPort *rp, struct MTImage *img,
    LONG sx, LONG sy, LONG sw, LONG sh,
    LONG dx, LONG dy, LONG dw, LONG dh);

#endif /* MEDIATYPES_MT_CGX_H */
