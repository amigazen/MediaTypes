/*
 * mt_image.c - MTImage residency, master bands, draw (V51).
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <graphics/gfx.h>
#include <graphics/gfxbase.h>
#include <graphics/rastport.h>
#include <graphics/view.h>
#include <intuition/screens.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/utility.h>
#include <utility/tagitem.h>

extern struct GfxBase *GfxBase;

static ULONG mt_mask_bytes_per_row(ULONG w);

#include <libraries/mtimage.h>
#include <mediatypes/mt_internal.h>

#include "mt_cgx.h"

static void mt_image_recount(struct MTImage *img);

struct MTLibraryInfo *
MTObtainLibraryInfo(struct MediaTypesLib *mtl)
{
    if (mtl == NULL) {
        return NULL;
    }
    return &mtl->mtl_LibInfo;
}

struct MTImage *
MTImageCreate(struct MediaTypesLib *mtl, ULONG w, ULONG h, ULONG fmt)
{
    struct MTImage *img;

    img = (struct MTImage *)MTPoolAlloc(mtl, sizeof(struct MTImage),
        MEMF_PUBLIC | MEMF_CLEAR);
    if (img == NULL) {
        return NULL;
    }
    InitSemaphore(&img->mti_Lock);
    img->mti_RefCount = 1;
    img->mti_Owner = FindTask(NULL);
    img->mti_Width = w;
    img->mti_Height = h;
    img->mti_PixFmt = fmt ? fmt : MTPF_RGB24;
    /* Stills default to one frame; codecs raise FrameCount for anim. */
    img->mti_FrameCount = 1;
    return img;
}

LONG
MTImageSetGeometry(struct MediaTypesLib *mtl, struct MTImage *img,
    ULONG w, ULONG h, ULONG fmt)
{
    if (img == NULL || w == 0 || h == 0) {
        return MTERROR_PARAM_INVALID;
    }
    ObtainSemaphore(&img->mti_Lock);
    if (img->mti_Master != NULL &&
        (img->mti_Width != w || img->mti_Height != h || img->mti_PixFmt != fmt)) {
        MTPoolFreeVec(mtl, img->mti_Master);
        img->mti_Master = NULL;
        img->mti_MasterSize = 0;
        img->mti_ReadyRows = 0;
    }
    if (img->mti_Mask != NULL &&
        (img->mti_Width != w || img->mti_Height != h || img->mti_PixFmt != fmt)) {
        FreeMem(img->mti_Mask,
            mt_mask_bytes_per_row(img->mti_Width) * img->mti_Height);
        img->mti_Mask = NULL;
        img->mti_Flags &= ~MTIF_HAS_MASK;
    }
    img->mti_Width = w;
    img->mti_Height = h;
    img->mti_PixFmt = fmt ? fmt : MTPF_RGB24;
    if (img->mti_FrameCount == 0) {
        img->mti_FrameCount = 1;
    }
    mt_image_recount(img);
    ReleaseSemaphore(&img->mti_Lock);
    return MTERROR_OK;
}

static ULONG
mt_bytes_per_pixel(ULONG fmt)
{
    switch (fmt) {
    case MTPF_RGBA32:
    case MTPF_ARGB32:
        return 4;
    case MTPF_RGB24:
        return 3;
    case MTPF_CLUT8:
    case MTPF_GRAY8:
        return 1;
    default:
        return 3;
    }
}

static ULONG
mt_mask_bytes_per_row(ULONG w)
{
    return ((w + 15UL) / 16UL) * 2UL;
}

/*
 * Recompute derived Chip / Fast / total from current reps.
 * Caller must hold mti_Lock (or own the image exclusively).
 * Encoded caller buffers are never counted here.
 */
static void
mt_image_recount(struct MTImage *img)
{
    /* chip/fast are SAS/C storage-class keywords — do not use as names. */
    ULONG chip_bytes;
    ULONG fast_bytes;
    ULONG masksz;

    chip_bytes = 0;
    fast_bytes = 0;
    if (img == NULL) {
        return;
    }
    if (img->mti_Master != NULL) {
        fast_bytes = img->mti_MasterSize;
    }
    if (img->mti_Mask != NULL && img->mti_Width > 0 && img->mti_Height > 0) {
        masksz = mt_mask_bytes_per_row(img->mti_Width) * img->mti_Height;
        chip_bytes = masksz;
    }
    img->mti_MemoryChip = chip_bytes;
    img->mti_MemoryFast = fast_bytes;
    img->mti_Memory = chip_bytes + fast_bytes;
}

/*
 * Build a 1-bit Amiga mask (1=opaque) from RGBA/ARGB master alpha.
 * Caller must hold mti_Lock. Threshold matches imgsource (>=128).
 * Hot loops walk pointers only: the library is built for 68000, where
 * every 32-bit multiply is a runtime call.
 */
static LONG
mt_ensure_mask_locked(struct MTImage *img)
{
    ULONG bpr;
    ULONG size;
    ULONG y;
    ULONG x;
    ULONG w;
    ULONG ready;
    UBYTE *mask;
    UBYTE *mrow;
    UBYTE *mp;
    UBYTE *p;
    UBYTE acc;
    UBYTE bit;

    if (img == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    if (img->mti_Mask != NULL) {
        return MTERROR_OK;
    }
    if (img->mti_PixFmt != MTPF_RGBA32 && img->mti_PixFmt != MTPF_ARGB32) {
        return MTERROR_OK;
    }
    if (img->mti_Master == NULL || img->mti_ReadyRows < img->mti_Height) {
        return MTERROR_NOTREADY;
    }

    w = img->mti_Width;
    bpr = mt_mask_bytes_per_row(w);
    size = bpr * img->mti_Height;
    /* Chip: BltMaskBitMapRastPort requires a Chip plane on classic Amiga. */
    mask = (UBYTE *)AllocMem(size, MEMF_CHIP | MEMF_PUBLIC | MEMF_CLEAR);
    if (mask == NULL) {
        return MTERROR_NO_MEMORY;
    }

    ready = img->mti_Height;
    p = (UBYTE *)img->mti_Master;
    if (img->mti_PixFmt == MTPF_RGBA32) {
        p += 3;
    }
    mrow = mask;
    for (y = 0; y < ready; y++) {
        mp = mrow;
        acc = 0;
        bit = 0x80;
        for (x = 0; x < w; x++) {
            if (*p >= 128) {
                acc |= bit;
            }
            p += 4;
            bit >>= 1;
            if (bit == 0) {
                *mp++ = acc;
                acc = 0;
                bit = 0x80;
            }
        }
        if (bit != 0x80) {
            *mp = acc;
        }
        mrow += bpr;
    }

    img->mti_Mask = (PLANEPTR)mask;
    img->mti_Flags |= MTIF_HAS_MASK | MTIF_HAS_ALPHA;
    mt_image_recount(img);
    return MTERROR_OK;
}

/* Squared differences −255..255 so the pen search needs no multiplies. */
static UWORD mt_sq[511];
static BOOL mt_sq_ready;

static VOID
mt_init_squares(VOID)
{
    LONG i;
    LONG d;

    if (mt_sq_ready) {
        return;
    }
    for (i = 0; i < 511; i++) {
        d = i - 255;
        mt_sq[i] = (UWORD)(d * d);
    }
    mt_sq_ready = TRUE;
}

static UBYTE
mt_nearest_pen(struct MediaTypesLib *mtl, UBYTE r, UBYTE g, UBYTE b)
{
    ULONG p;
    ULONG n;
    ULONG best;
    ULONG bestd;
    ULONG d;
    UWORD *sqr;
    UWORD *sqg;
    UWORD *sqb;
    UBYTE *pr;
    UBYTE *pg;
    UBYTE *pb;

    sqr = &mt_sq[255 + (LONG)r];
    sqg = &mt_sq[255 + (LONG)g];
    sqb = &mt_sq[255 + (LONG)b];
    pr = mtl->mtl_PenR;
    pg = mtl->mtl_PenG;
    pb = mtl->mtl_PenB;
    n = mtl->mtl_PenCount;
    best = 0;
    bestd = 0xFFFFFFFFUL;
    for (p = 0; p < n; p++) {
        d = (ULONG)sqr[-(LONG)pr[p]] + (ULONG)sqg[-(LONG)pg[p]]
            + (ULONG)sqb[-(LONG)pb[p]];
        if (d < bestd) {
            bestd = d;
            best = p;
            if (d == 0) {
                break;
            }
        }
    }
    return (UBYTE)best;
}

VOID
MTImageFreePenCache(struct MediaTypesLib *mtl)
{
    if (mtl == NULL) {
        return;
    }
    if (mtl->mtl_PenLUT != NULL) {
        FreeMem(mtl->mtl_PenLUT, MT_PENLUT_SIZE);
        mtl->mtl_PenLUT = NULL;
    }
    if (mtl->mtl_PenSeen != NULL) {
        FreeMem(mtl->mtl_PenSeen, MT_PENLUT_SIZE);
        mtl->mtl_PenSeen = NULL;
    }
    mtl->mtl_PenCM = NULL;
    mtl->mtl_PenCount = 0;
    mtl->mtl_PenSig = 0;
}

/*
 * Caller holds mtl_Lock[MT_IMAGE_LOCK]. Snapshots the ColorMap and keeps
 * the RGB555 → pen cache only while the palette is unchanged, so a page
 * of PNGs on one screen pays the nearest-pen search once per colour.
 */
static LONG
mt_refresh_pen_cache(struct MediaTypesLib *mtl, struct ColorMap *cm)
{
    ULONG *rgb32;
    ULONG ncolors;
    ULONG i;
    ULONG sig;
    ULONG *clr;
    UBYTE r, g, b;

    ncolors = cm->Count;
    if (ncolors < 2) {
        ncolors = 2;
    }
    if (ncolors > 256) {
        ncolors = 256;
    }

    if (mtl->mtl_PenLUT == NULL) {
        mtl->mtl_PenLUT = (UBYTE *)AllocMem(MT_PENLUT_SIZE, MEMF_PUBLIC);
    }
    if (mtl->mtl_PenSeen == NULL) {
        mtl->mtl_PenSeen = (UBYTE *)AllocMem(MT_PENLUT_SIZE,
            MEMF_PUBLIC | MEMF_CLEAR);
        mtl->mtl_PenCM = NULL;
    }
    if (mtl->mtl_PenLUT == NULL || mtl->mtl_PenSeen == NULL) {
        MTImageFreePenCache(mtl);
        return MTERROR_NO_MEMORY;
    }

    rgb32 = (ULONG *)AllocMem(256 * 3 * sizeof(ULONG), MEMF_PUBLIC);
    if (rgb32 == NULL) {
        return MTERROR_NO_MEMORY;
    }
    GetRGB32(cm, 0, ncolors, rgb32);

    sig = ncolors;
    for (i = 0; i < ncolors * 3; i++) {
        sig = ((sig << 5) | (sig >> 27)) ^ (rgb32[i] >> 24);
    }

    if (mtl->mtl_PenCM != cm || mtl->mtl_PenCount != ncolors
        || mtl->mtl_PenSig != sig) {
        for (i = 0; i < ncolors; i++) {
            r = (UBYTE)(rgb32[i * 3 + 0] >> 24);
            g = (UBYTE)(rgb32[i * 3 + 1] >> 24);
            b = (UBYTE)(rgb32[i * 3 + 2] >> 24);
            mtl->mtl_PenR[i] = r;
            mtl->mtl_PenG[i] = g;
            mtl->mtl_PenB[i] = b;
        }
        clr = (ULONG *)mtl->mtl_PenSeen;
        for (i = 0; i < MT_PENLUT_SIZE / 4; i++) {
            clr[i] = 0;
        }
        mtl->mtl_PenCM = cm;
        mtl->mtl_PenCount = ncolors;
        mtl->mtl_PenSig = sig;
    }

    FreeMem(rgb32, 256 * 3 * sizeof(ULONG));
    mt_init_squares();
    return MTERROR_OK;
}

LONG
MTImageEnsureMaster(struct MediaTypesLib *mtl, struct MTImage *img)
{
    ULONG bpp;
    ULONG size;

    if (img == NULL || img->mti_Width == 0 || img->mti_Height == 0) {
        return MTERROR_PARAM_INVALID;
    }
    ObtainSemaphore(&img->mti_Lock);
    if (img->mti_Master != NULL) {
        ReleaseSemaphore(&img->mti_Lock);
        return MTERROR_OK;
    }
    bpp = mt_bytes_per_pixel(img->mti_PixFmt);
    size = img->mti_Width * img->mti_Height * bpp;
    img->mti_Master = MTPoolAlloc(mtl, size, MEMF_PUBLIC | MEMF_CLEAR);
    if (img->mti_Master == NULL) {
        ReleaseSemaphore(&img->mti_Lock);
        return MTERROR_NO_MEMORY;
    }
    img->mti_MasterSize = size;
    mt_image_recount(img);
    ReleaseSemaphore(&img->mti_Lock);
    return MTERROR_OK;
}

LONG
MTImageWriteRows(struct MediaTypesLib *mtl, struct MTImage *img,
    ULONG y0, ULONG y1, APTR rows, ULONG bytesPerRow)
{
    ULONG bpp;
    ULONG y;
    UBYTE *dst;
    UBYTE *src;

    if (img == NULL || rows == NULL || y1 <= y0) {
        return MTERROR_PARAM_INVALID;
    }
    if (MTImageEnsureMaster(mtl, img) != MTERROR_OK) {
        return MTERROR_NO_MEMORY;
    }

    ObtainSemaphore(&img->mti_Lock);
    bpp = mt_bytes_per_pixel(img->mti_PixFmt);
    if (bytesPerRow == 0) {
        bytesPerRow = img->mti_Width * bpp;
    }
    src = (UBYTE *)rows;
    for (y = y0; y < y1 && y < img->mti_Height; y++) {
        dst = (UBYTE *)img->mti_Master + y * img->mti_Width * bpp;
        CopyMem(src, dst, img->mti_Width * bpp);
        src += bytesPerRow;
    }
    if (y1 > img->mti_ReadyRows) {
        img->mti_ReadyRows = y1;
        if (img->mti_ReadyRows > img->mti_Height) {
            img->mti_ReadyRows = img->mti_Height;
        }
    }
    if (img->mti_ReadyRows >= img->mti_Height) {
        img->mti_Flags |= MTIF_COMPLETE;
    }
    /* Coalesced progressive MTEV_ROWS while a job is bound to this image. */
    {
        struct MTJob *aj;
        ULONG ready;
        ULONG step;

        aj = img->mti_ActiveJob;
        ready = img->mti_ReadyRows;
        ReleaseSemaphore(&img->mti_Lock);
        if (aj != NULL && aj->mtj_ReplyPort != NULL &&
            !(aj->mtj_Flags & MTJF_DONE)) {
            step = MT_ROWS_COALESCE;
            if (img->mti_Height > 0 && step > img->mti_Height / 8UL) {
                step = img->mti_Height / 8UL;
            }
            if (step < 1) {
                step = 1;
            }
            if (ready >= img->mti_Height ||
                ready >= aj->mtj_LastEventRows + step) {
                aj->mtj_LastEventRows = ready;
                MTPostEvent(mtl, aj, MTEV_ROWS, 0, ready, 0);
            }
        }
        return MTERROR_OK;
    }
}

struct MTImage *
MTObtainImageA(struct MediaTypesLib *mtl, Object *o, struct TagItem *attrs)
{
    struct MTObjectData *mod;
    struct MTImage *img;

    (void)attrs;
    if (mtl == NULL || o == NULL || mtl->mtl_MTClass == NULL) {
        return NULL;
    }
    mod = INST_DATA(mtl->mtl_MTClass, o);
    if (mod->mto_Image != NULL) {
        ObtainSemaphore(&mod->mto_Image->mti_Lock);
        mod->mto_Image->mti_RefCount++;
        ReleaseSemaphore(&mod->mto_Image->mti_Lock);
        return mod->mto_Image;
    }
    img = MTImageCreate(mtl, 0, 0, MTPF_RGB24);
    if (img == NULL) {
        return NULL;
    }
    /* MTImageCreate already sets RefCount=1 for the object-owned image. */
    img->mti_Object = o;
    mod->mto_Image = img;
    return img;
}

VOID
MTReleaseImage(struct MediaTypesLib *mtl, struct MTImage *img)
{
    LONG refs;

    if (img == NULL) {
        return;
    }
    ObtainSemaphore(&img->mti_Lock);
    img->mti_RefCount--;
    refs = img->mti_RefCount;
    ReleaseSemaphore(&img->mti_Lock);
    if (refs > 0) {
        return;
    }
    if (img->mti_Master != NULL) {
        MTPoolFreeVec(mtl, img->mti_Master);
        img->mti_Master = NULL;
        img->mti_MasterSize = 0;
    }
    if (img->mti_Mask != NULL) {
        FreeMem(img->mti_Mask,
            mt_mask_bytes_per_row(img->mti_Width) * img->mti_Height);
        img->mti_Mask = NULL;
        img->mti_Flags &= ~(MTIF_HAS_MASK | MTIF_HAS_ALPHA);
    }
    img->mti_Memory = 0;
    img->mti_MemoryChip = 0;
    img->mti_MemoryFast = 0;
    MTPoolFreeVec(mtl, img);
}

struct MTImage *
MTObtainThumbnailA(struct MediaTypesLib *mtl, Object *o, struct TagItem *attrs)
{
    return MTObtainImageA(mtl, o, attrs);
}

/*
 * Codecs leave Fast RGB24/RGBA32. Draw prefers CyberGraphX when available:
 * WritePixelArray / ScalePixelArray on deep CGX bitmaps (15/16/24/32).
 * Otherwise remap to ColorMap pens + WriteChunkyPixels / WritePixelArray8.
 * Alpha becomes mti_Mask (1=opaque) for clients that blit with a mask.
 *
 * srcRect selects the source region (NULL = full ready image). dstRect
 * is the output box — when its size differs from the source, nearest-
 * neighbour scaling is applied (Bresenham steps; no per-pixel multiply).
 */
LONG
MTDrawImageA(struct MediaTypesLib *mtl, struct RastPort *rp, struct MTImage *img,
    struct Rectangle *srcRect, struct Rectangle *dstRect, struct TagItem *attrs)
{
    LONG dx, dy, dw, dh;
    LONG sx, sy;
    LONG sw, sh;
    ULONG y;
    ULONG x;
    ULONG bpp;
    ULONG ready;
    ULONG idx;
    ULONG srcstride;
    ULONG roff;
    ULONG y_acc;
    ULONG x_acc;
    UBYTE *base;
    UBYTE *srow;
    UBYTE *p;
    UBYTE *drow;
    UBYTE *d;
    UBYTE *chunky;
    UBYTE *lut;
    UBYTE *seen;
    struct Screen *scr;
    struct ColorMap *cm;
    struct RastPort temprp;
    struct BitMap *tempbm;
    LONG rowbytes;
    LONG rc;
    ULONG chunkysize;
    ULONG depth;
    ULONG bmflags;
    BOOL usechunky;

    if (rp == NULL || img == NULL) {
        return MTERROR_PARAM_INVALID;
    }

    scr = (struct Screen *)GetTagData(MTIA_Screen, NULL, attrs);
    cm = (struct ColorMap *)GetTagData(MTIA_ColorMap, NULL, attrs);
    if (cm == NULL && scr != NULL) {
        cm = scr->ViewPort.ColorMap;
    }

    ObtainSemaphore(&img->mti_Lock);
    ready = img->mti_ReadyRows;
    if (ready == 0 || img->mti_Master == NULL) {
        ReleaseSemaphore(&img->mti_Lock);
        return MTERROR_NOTREADY;
    }

    (void)mt_ensure_mask_locked(img);

    sx = 0;
    sy = 0;
    sw = (LONG)img->mti_Width;
    sh = (LONG)ready;
    if (srcRect != NULL) {
        sx = srcRect->MinX;
        sy = srcRect->MinY;
        sw = srcRect->MaxX - srcRect->MinX + 1;
        sh = srcRect->MaxY - srcRect->MinY + 1;
    }
    if (dstRect != NULL) {
        dx = dstRect->MinX;
        dy = dstRect->MinY;
        dw = dstRect->MaxX - dstRect->MinX + 1;
        dh = dstRect->MaxY - dstRect->MinY + 1;
    } else {
        dx = 0;
        dy = 0;
        dw = sw;
        dh = sh;
    }
    if (sx < 0 || sy < 0 || sw < 1 || sh < 1 || dw < 1 || dh < 1) {
        ReleaseSemaphore(&img->mti_Lock);
        return MTERROR_PARAM_INVALID;
    }
    if ((ULONG)sx >= img->mti_Width || (ULONG)sy >= ready) {
        ReleaseSemaphore(&img->mti_Lock);
        return MTERROR_PARAM_INVALID;
    }
    if ((ULONG)(sx + sw) > img->mti_Width) {
        sw = (LONG)img->mti_Width - sx;
    }
    if ((ULONG)(sy + sh) > ready) {
        sh = (LONG)ready - sy;
    }
    if (sw < 1 || sh < 1) {
        ReleaseSemaphore(&img->mti_Lock);
        return MTERROR_PARAM_INVALID;
    }

    bpp = mt_bytes_per_pixel(img->mti_PixFmt);
    srcstride = img->mti_Width * bpp;
    roff = (img->mti_PixFmt == MTPF_ARGB32) ? 1 : 0;
    rc = MTERROR_OK;
    base = (UBYTE *)img->mti_Master + (ULONG)sy * srcstride
        + (ULONG)sx * bpp + roff;

    if (img->mti_PixFmt != MTPF_RGB24 && img->mti_PixFmt != MTPF_RGBA32
        && img->mti_PixFmt != MTPF_ARGB32) {
        SetAPen(rp, 1);
        RectFill(rp, dx, dy, dx + dw - 1, dy + dh - 1);
        ReleaseSemaphore(&img->mti_Lock);
        return MTERROR_OK;
    }

    /* Optional CGX deep path (15/16/24/32); no-op if library absent. */
    if (MTCgxDrawImage(rp, img, sx, sy, sw, sh, dx, dy, dw, dh)) {
        ReleaseSemaphore(&img->mti_Lock);
        return MTERROR_OK;
    }

    if (cm == NULL || rp->BitMap == NULL) {
        /* No ColorMap: last-resort pen cube (wrong on WB — pass MTIA_Screen). */
        srow = base;
        y_acc = 0;
        for (y = 0; y < (ULONG)dh; y++) {
            p = srow;
            x_acc = 0;
            for (x = 0; x < (ULONG)dw; x++) {
                SetAPen(rp, (ULONG)((p[0] / 51) * 36 + (p[1] / 51) * 6
                    + (p[2] / 51)));
                WritePixel(rp, dx + (LONG)x, dy + (LONG)y);
                x_acc += (ULONG)sw;
                while (x_acc >= (ULONG)dw) {
                    x_acc -= (ULONG)dw;
                    p += bpp;
                }
            }
            y_acc += (ULONG)sh;
            while (y_acc >= (ULONG)dh) {
                y_acc -= (ULONG)dh;
                srow += srcstride;
            }
        }
        ReleaseSemaphore(&img->mti_Lock);
        return MTERROR_OK;
    }

    /*
     * WriteChunkyPixels (V45+): packed rows. Pre-V45 Array8 needs
     * pitch 16*((w+15)/16) — not RASSIZE (that is planar bytes).
     */
    usechunky = (BOOL)(GfxBase != NULL
        && GfxBase->LibNode.lib_Version >= 45);
    if (usechunky) {
        rowbytes = dw;
    } else {
        rowbytes = (LONG)(((ULONG)dw + 15UL) & ~15UL);
    }
    chunkysize = (ULONG)rowbytes * (ULONG)dh;
    chunky = (UBYTE *)AllocMem(chunkysize, MEMF_PUBLIC | MEMF_CLEAR);
    if (chunky == NULL) {
        ReleaseSemaphore(&img->mti_Lock);
        return MTERROR_NO_MEMORY;
    }

    ObtainSemaphore(&mtl->mtl_Lock[MT_IMAGE_LOCK]);
    rc = mt_refresh_pen_cache(mtl, cm);
    if (rc == MTERROR_OK) {
        lut = mtl->mtl_PenLUT;
        seen = mtl->mtl_PenSeen;
        drow = chunky;
        srow = base;
        y_acc = 0;
        for (y = 0; y < (ULONG)dh; y++) {
            p = srow;
            d = drow;
            x_acc = 0;
            for (x = 0; x < (ULONG)dw; x++) {
                idx = ((ULONG)(p[0] & 0xF8) << 7)
                    | ((ULONG)(p[1] & 0xF8) << 2)
                    | (ULONG)(p[2] >> 3);
                if (!seen[idx]) {
                    lut[idx] = mt_nearest_pen(mtl, p[0], p[1], p[2]);
                    seen[idx] = 0xFF;
                }
                *d++ = lut[idx];
                x_acc += (ULONG)sw;
                while (x_acc >= (ULONG)dw) {
                    x_acc -= (ULONG)dw;
                    p += bpp;
                }
            }
            y_acc += (ULONG)sh;
            while (y_acc >= (ULONG)dh) {
                y_acc -= (ULONG)dh;
                srow += srcstride;
            }
            drow += rowbytes;
        }
    }
    ReleaseSemaphore(&mtl->mtl_Lock[MT_IMAGE_LOCK]);

    if (rc == MTERROR_OK) {
        if (usechunky) {
            WriteChunkyPixels(rp, dx, dy, dx + dw - 1, dy + dh - 1,
                chunky, rowbytes);
        } else {
            depth = GetBitMapAttr(rp->BitMap, BMA_DEPTH);
            bmflags = GetBitMapAttr(rp->BitMap, BMA_FLAGS) & BMF_INTERLEAVED;
            tempbm = AllocBitMap((ULONG)dw, 1, depth, bmflags, NULL);
            if (tempbm != NULL) {
                InitRastPort(&temprp);
                temprp.BitMap = tempbm;
                WritePixelArray8(rp, dx, dy, dx + dw - 1, dy + dh - 1,
                    chunky, &temprp);
                WaitBlit();
                FreeBitMap(tempbm);
            } else {
                rc = MTERROR_NO_MEMORY;
            }
        }
    }

    FreeMem(chunky, chunkysize);
    ReleaseSemaphore(&img->mti_Lock);
    return rc;
}

ULONG
MTPurgeMemoryA(struct MediaTypesLib *mtl, struct TagItem *attrs)
{
    (void)attrs;
    (void)mtl;
    return 0;
}

VOID
MTSetMemoryBudgetA(struct MediaTypesLib *mtl, struct TagItem *attrs)
{
    struct TagItem *tag;
    struct TagItem *tstate;

    if (mtl == NULL) {
        return;
    }
    tstate = attrs;
    while ((tag = NextTagItem(&tstate)) != NULL) {
        /* MTMBA_Budget preferred; MTA_Memory kept as write-budget compat. */
        if (tag->ti_Tag == MTMBA_Budget || tag->ti_Tag == MTA_Memory) {
            mtl->mtl_MemBudget = tag->ti_Data;
        }
    }
}

VOID
MTPostEvent(struct MediaTypesLib *mtl, struct MTJob *job, ULONG type,
    ULONG y0, ULONG y1, LONG error)
{
    struct MTEvent *ev;
    struct MsgPort *port;

    if (mtl == NULL || job == NULL) {
        return;
    }
    port = job->mtj_ReplyPort;
    if (port == NULL) {
        return;
    }
    ev = (struct MTEvent *)AllocMem(sizeof(struct MTEvent), MEMF_PUBLIC | MEMF_CLEAR);
    if (ev == NULL) {
        return;
    }
    ev->mte_Message.mn_Node.ln_Type = NT_MESSAGE;
    ev->mte_Message.mn_Length = sizeof(struct MTEvent);
    ev->mte_Message.mn_ReplyPort = NULL;
    ev->mte_Type = type;
    ev->mte_Job = job;
    ev->mte_Cookie = job->mtj_Cookie;
    ev->mte_Error = error;
    if (job->mtj_Image != NULL) {
        ev->mte_Width = job->mtj_Image->mti_Width;
        ev->mte_Height = job->mtj_Image->mti_Height;
    }
    ev->mte_Y0 = y0;
    ev->mte_Y1 = y1;
    PutMsg(port, (struct Message *)ev);
}
