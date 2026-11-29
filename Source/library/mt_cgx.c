/*
 * mt_cgx.c - optional CyberGraphX deep-screen blit for DrawMTImageA.
 *
 * When cybergraphics.library is present and the destination BitMap is a
 * CGX bitmap deeper than LUT8, write RGB/RGBA/ARGB masters via
 * WritePixelArray / ScalePixelArray (handles 15/16/24/32 dest formats).
 * Otherwise callers fall back to the classic pen + WriteChunkyPixels path.
 *
 * Open is lazy (first draw), never from L_OpenLibs: a broken CGX Init
 * must not prevent mediatypes.library / AWebGo from opening.
 */

#include <exec/types.h>
#include <exec/libraries.h>
#include <graphics/gfx.h>
#include <graphics/rastport.h>
#include <proto/exec.h>
#include <proto/cybergraphics.h>
#include <cybergraphx/cybergraphics.h>

#include <libraries/mtimage.h>
#include <libraries/mediatypes.h>
#include <mediatypes/mt_internal.h>

#include "mt_cgx.h"

struct Library *CyberGfxBase = NULL;

/* One-shot probe so we do not retry OpenLibrary every blit after a miss. */
static LONG g_cgx_tried = FALSE;

LONG
MTCgxOpen(void)
{
    if (CyberGfxBase != NULL) {
        return TRUE;
    }
    if (g_cgx_tried) {
        return FALSE;
    }
    g_cgx_tried = TRUE;
    /* V41+: WritePixelArray / ScalePixelArray / GetCyberMapAttr. */
    CyberGfxBase = OpenLibrary(CYBERGFXNAME, 41);
    return (CyberGfxBase != NULL) ? TRUE : FALSE;
}

VOID
MTCgxClose(void)
{
    if (CyberGfxBase != NULL) {
        CloseLibrary(CyberGfxBase);
        CyberGfxBase = NULL;
    }
    g_cgx_tried = FALSE;
}

LONG
MTCgxIsCyberBitMap(struct BitMap *bm)
{
    ULONG attr;

    if (!MTCgxOpen() || bm == NULL) {
        return FALSE;
    }
    attr = GetCyberMapAttr(bm, CYBRMATTR_ISCYBERGFX);
    return (attr == (ULONG)-1) ? TRUE : FALSE;
}

static UBYTE
mt_cgx_rectfmt(ULONG pixfmt)
{
    if (pixfmt == MTPF_ARGB32) {
        return (UBYTE)RECTFMT_ARGB;
    }
    if (pixfmt == MTPF_RGBA32) {
        return (UBYTE)RECTFMT_RGBA;
    }
    return (UBYTE)RECTFMT_RGB;
}

LONG
MTCgxDrawImage(struct RastPort *rp, struct MTImage *img,
    LONG sx, LONG sy, LONG sw, LONG sh,
    LONG dx, LONG dy, LONG dw, LONG dh)
{
    struct BitMap *bm;
    ULONG pixfmt;
    ULONG bpp;
    ULONG srcmod;
    UBYTE *base;
    UBYTE rectfmt;
    LONG scale;

    if (rp == NULL || img == NULL) {
        return FALSE;
    }
    bm = rp->BitMap;
    if (bm == NULL || !MTCgxIsCyberBitMap(bm)) {
        return FALSE;
    }

    /*
     * LUT8 Cyber screens still need pens / WriteChunkyPixels — CGX
     * WritePixelArray RGB only targets depths > 8.
     */
    pixfmt = GetCyberMapAttr(bm, CYBRMATTR_PIXFMT);
    if (pixfmt == PIXFMT_LUT8) {
        return FALSE;
    }

    if (img->mti_Master == NULL) {
        return FALSE;
    }
    if (img->mti_PixFmt != MTPF_RGB24 && img->mti_PixFmt != MTPF_RGBA32
        && img->mti_PixFmt != MTPF_ARGB32) {
        return FALSE;
    }
    if (sw < 1 || sh < 1 || dw < 1 || dh < 1) {
        return FALSE;
    }

    if (img->mti_PixFmt == MTPF_RGB24) {
        bpp = 3;
    } else {
        bpp = 4;
    }
    srcmod = img->mti_Width * bpp;
    base = (UBYTE *)img->mti_Master + (ULONG)sy * srcmod + (ULONG)sx * bpp;
    rectfmt = mt_cgx_rectfmt(img->mti_PixFmt);
    scale = (dw != sw || dh != sh);

    if (scale) {
        ScalePixelArray(base, (UWORD)sw, (UWORD)sh, (UWORD)srcmod, rp,
            (UWORD)dx, (UWORD)dy, (UWORD)dw, (UWORD)dh, rectfmt);
    } else {
        WritePixelArray(base, 0, 0, (UWORD)srcmod, rp,
            (UWORD)dx, (UWORD)dy, (UWORD)dw, (UWORD)dh, rectfmt);
    }
    return TRUE;
}
