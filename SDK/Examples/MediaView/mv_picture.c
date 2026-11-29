/*
 * mv_picture.c - picture display window (MultiView-style view pane).
 *
 * Paints with DrawMTImageA. Zoom modes:
 *   FIT    - aspect-fit into the inner window (default)
 *   ACTUAL - 1:1, centered / clipped
 *   CUSTOM - zoomPct percent scale, centered / clipped
 *
 * Scalable formats (SVG): by default the master is re-decoded at the
 * destination pixel size (MTJA_OutWidth/Height). FastScale stretches
 * the existing master instead (live window drag / user toggle).
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <intuition/intuition.h>
#include <graphics/gfx.h>
#include <graphics/gfxmacros.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/mediatypes.h>
#include <string.h>
#include <stdio.h>

#include <libraries/mediatypes.h>
#include <libraries/mediatypesclass.h>
#include <libraries/mtimage.h>
#include "mediaview.h"

#define MV_SIZE_SLOP  2L

LONG
MVOpenPictureWindow(struct MVApp *app)
{
    struct Window *w;

    if (app == NULL || app->screen == NULL) {
        return FALSE;
    }
    if (app->picWin != NULL) {
        return TRUE;
    }

    w = OpenWindowTags(NULL,
        WA_PubScreen, (ULONG)app->screen,
        WA_Title, (ULONG)MV_NAME,
        WA_DragBar, TRUE,
        WA_DepthGadget, TRUE,
        WA_CloseGadget, TRUE,
        WA_SizeGadget, TRUE,
        WA_SizeBBottom, TRUE,
        WA_Activate, TRUE,
        WA_SimpleRefresh, TRUE,
        WA_NewLookMenus, TRUE,
        WA_IDCMP, MV_PIC_IDCMP,
        WA_MinWidth, 160L,
        WA_MinHeight, 120L,
        WA_MaxWidth, ~0L,
        WA_MaxHeight, ~0L,
        WA_InnerWidth, 320L,
        WA_InnerHeight, 240L,
        TAG_END);
    if (w == NULL) {
        return FALSE;
    }
    app->picWin = w;
    return TRUE;
}

VOID
MVClosePictureWindow(struct MVApp *app)
{
    if (app == NULL) {
        return;
    }
    if (app->picWin != NULL) {
        CloseWindow(app->picWin);
        app->picWin = NULL;
    }
}

VOID
MVSetPictureTitle(struct MVApp *app)
{
    STRPTR name;
    STRPTR zoom;
    STRPTR scale;

    if (app == NULL || app->picWin == NULL) {
        return;
    }
    name = FilePart(app->path);
    if (name == NULL || name[0] == '\0') {
        name = (STRPTR)MV_NAME;
    }
    if (app->zoomMode == MV_ZOOM_FIT) {
        zoom = "Fit";
    } else if (app->zoomMode == MV_ZOOM_ACTUAL) {
        zoom = "100%";
    } else {
        sprintf((char *)app->valBuf, "%ld%%", app->zoomPct);
        zoom = app->valBuf;
    }
    scale = "";
    if (app->scalable) {
        scale = app->fastScale ? " Fast" : " HQ";
    }
    /* picTitle must outlive this call — Intuition keeps the pointer. */
    if (app->imgW > 0 && app->imgH > 0) {
        sprintf((char *)app->picTitle, "%s - %s (%lu x %lu) %s%s%s",
            MV_NAME, name, app->imgW, app->imgH, zoom, scale,
            app->dirty ? " *" : "");
    } else {
        sprintf((char *)app->picTitle, "%s - %s", MV_NAME, name);
    }
    app->picTitle[MV_TITLE_MAX - 1] = '\0';
    SetWindowTitles(app->picWin, app->picTitle, (UBYTE *)-1);
}

VOID
MVToggleFastScale(struct MVApp *app)
{
    if (app == NULL || !app->scalable) {
        return;
    }
    app->fastScale = !app->fastScale;
    MVDebug(app, "FastScale=%ld", app->fastScale);
    MVSetPictureTitle(app);
    MVPaintPicture(app);
}

/*
 * Rebuild the MT object from the retained file buffer and decode at the
 * requested layout size.  Memory MTSource cannot rewind after Consume,
 * so a fresh object is required for each re-rasterize.
 */
LONG
MVRerasterize(struct MVApp *app, LONG outW, LONG outH)
{
    Object *o;
    struct MTJob *job;
    struct MTImage *img;
    LONG err;
    ULONG ifbits;

    if (app == NULL || app->fileData == NULL || app->fileLen == 0) {
        return FALSE;
    }
    if (outW < 1) {
        outW = 1;
    }
    if (outH < 1) {
        outH = 1;
    }
    if (outW > 2048) {
        outW = 2048;
    }
    if (outH > 2048) {
        outH = 2048;
    }
    if (app->image != NULL &&
        (LONG)app->imgW >= outW - MV_SIZE_SLOP &&
        (LONG)app->imgW <= outW + MV_SIZE_SLOP &&
        (LONG)app->imgH >= outH - MV_SIZE_SLOP &&
        (LONG)app->imgH <= outH + MV_SIZE_SLOP) {
        return TRUE;
    }

    MVDebug(app, "MVRerasterize %ldx%ld (was %lux%lu)",
        outW, outH, app->imgW, app->imgH);

    if (app->metaList != NULL) {
        FreeMTMetadataList(app->metaList);
        app->metaList = NULL;
    }
    app->metaIface = NULL;
    app->picIface = NULL;
    if (app->image != NULL) {
        ReleaseMTImage(app->image);
        app->image = NULL;
    }
    if (app->object != NULL) {
        DisposeMTObject(app->object);
        app->object = NULL;
    }

    o = NewMTObject(NULL,
        MTA_SourceType, MTST_MEMORY,
        MTA_SourceAddress, app->fileData,
        MTA_SourceSize, app->fileLen,
        MTA_Name, app->path,
        TAG_END);
    if (o == NULL) {
        MVReportError(app, "Re-rasterize: NewMTObject failed");
        return FALSE;
    }
    app->object = o;

    ifbits = 0;
    GetMTAttrs(o, MTA_SupportedInterfaces, &ifbits, TAG_END);
    if (MediaTypesBase->lib_Version > 51 ||
        (MediaTypesBase->lib_Version == 51 &&
         MediaTypesBase->lib_Revision >= 1)) {
        app->picIface = (struct MTPictureIface *)GetMTInterfaceA(o,
            MTIID_PICTURE, NULL);
        app->metaIface = (struct MTMetadataIface *)GetMTInterfaceA(o,
            MTIID_METADATA, NULL);
    }

    job = SubmitMTJob(
        MTJA_Object, o,
        MTJA_Sync, TRUE,
        MTJA_OutWidth, (ULONG)outW,
        MTJA_OutHeight, (ULONG)outH,
        TAG_END);
    if (job == NULL) {
        MVReportError(app, "Re-rasterize: SubmitMTJob failed");
        return FALSE;
    }
    err = job->mtj_Error;
    if (MediaTypesBase->lib_Version > 51 ||
        (MediaTypesBase->lib_Version == 51 &&
         MediaTypesBase->lib_Revision >= 1)) {
        FreeMTJob(job);
    }
    if (err != MTERROR_OK) {
        MVDebug(app, "Re-rasterize decode err %ld", err);
        return FALSE;
    }

    img = ObtainMTImage(o, TAG_END);
    if (img == NULL || img->mti_Width == 0 || img->mti_Master == NULL) {
        if (img != NULL) {
            ReleaseMTImage(img);
        }
        return FALSE;
    }
    app->image = img;
    app->imgW = img->mti_Width;
    app->imgH = img->mti_Height;
    app->imgPixFmt = img->mti_PixFmt;
    return TRUE;
}

VOID
MVPaintPicture(struct MVApp *app)
{
    struct Window *w;
    struct RastPort *rp;
    struct Rectangle dst;
    struct Rectangle src;
    struct Rectangle *srcPtr;
    struct TagItem tags[3];
    LONG innerW;
    LONG innerH;
    LONG x0;
    LONG y0;
    LONG dw;
    LONG dh;
    LONG clipL;
    LONG clipT;
    LONG clipR;
    LONG clipB;
    LONG visL;
    LONG visT;
    LONG visR;
    LONG visB;
    ULONG iw;
    ULONG ih;
    LONG pct;
    LONG sx0;
    LONG sy0;
    LONG sx1;
    LONG sy1;

    if (app == NULL || app->picWin == NULL) {
        return;
    }
    w = app->picWin;
    rp = w->RPort;
    innerW = (LONG)w->Width - (LONG)w->BorderLeft - (LONG)w->BorderRight;
    innerH = (LONG)w->Height - (LONG)w->BorderTop - (LONG)w->BorderBottom;
    if (innerW < 1 || innerH < 1) {
        return;
    }

    SetAPen(rp, 0);
    RectFill(rp,
        w->BorderLeft, w->BorderTop,
        w->Width - w->BorderRight - 1,
        w->Height - w->BorderBottom - 1);

    if (app->image == NULL || app->imgW == 0 || app->imgH == 0) {
        MVDebug(app, "MVPaintPicture: nothing to draw (image=%08lx %lux%lu)",
            (ULONG)app->image, app->imgW, app->imgH);
        return;
    }

    /* Layout size is based on intrinsic (native) aspect for vectors. */
    iw = (app->nativeW != 0) ? app->nativeW : app->imgW;
    ih = (app->nativeH != 0) ? app->nativeH : app->imgH;
    srcPtr = NULL;

    if (app->zoomMode == MV_ZOOM_FIT) {
        if (iw * (ULONG)innerH > ih * (ULONG)innerW) {
            dw = innerW;
            dh = (LONG)((ih * (ULONG)innerW) / iw);
        } else {
            dh = innerH;
            dw = (LONG)((iw * (ULONG)innerH) / ih);
        }
        if (dw < 1) {
            dw = 1;
        }
        if (dh < 1) {
            dh = 1;
        }
    } else {
        pct = (app->zoomMode == MV_ZOOM_ACTUAL) ? 100L : app->zoomPct;
        if (pct < MV_ZOOM_MIN) {
            pct = MV_ZOOM_MIN;
        }
        if (pct > MV_ZOOM_MAX) {
            pct = MV_ZOOM_MAX;
        }
        dw = (LONG)((iw * (ULONG)pct) / 100UL);
        dh = (LONG)((ih * (ULONG)pct) / 100UL);
        if (dw < 1) {
            dw = 1;
        }
        if (dh < 1) {
            dh = 1;
        }
    }

    /*
     * Vectors: re-decode at the destination pixel size unless the user
     * asked for FastScale or a live SIZEVERIFY drag is in progress.
     */
    if (app->scalable && !app->fastScale && !app->sizing) {
        if (MVRerasterize(app, dw, dh)) {
            iw = app->imgW;
            ih = app->imgH;
            dw = (LONG)iw;
            dh = (LONG)ih;
            srcPtr = NULL;
        }
    }

    x0 = (LONG)w->BorderLeft + (innerW - dw) / 2;
    y0 = (LONG)w->BorderTop + (innerH - dh) / 2;

    /* Clip when the dest exceeds the inner window (zoom / oversized HQ). */
    if (dw > innerW || dh > innerH ||
        (app->zoomMode != MV_ZOOM_FIT &&
         !(app->scalable && !app->fastScale))) {
        /* Clip destination to the inner window; map clip back to source. */
        clipL = (LONG)w->BorderLeft;
        clipT = (LONG)w->BorderTop;
        clipR = (LONG)w->Width - (LONG)w->BorderRight - 1;
        clipB = (LONG)w->Height - (LONG)w->BorderBottom - 1;
        visL = x0;
        visT = y0;
        visR = x0 + dw - 1;
        visB = y0 + dh - 1;
        if (visL < clipL) {
            visL = clipL;
        }
        if (visT < clipT) {
            visT = clipT;
        }
        if (visR > clipR) {
            visR = clipR;
        }
        if (visB > clipB) {
            visB = clipB;
        }
        if (visR < visL || visB < visT) {
            return;
        }
        /* Source rect corresponding to the visible destination. */
        sx0 = ((visL - x0) * (LONG)iw) / dw;
        sy0 = ((visT - y0) * (LONG)ih) / dh;
        sx1 = ((visR - x0 + 1) * (LONG)iw) / dw - 1;
        sy1 = ((visB - y0 + 1) * (LONG)ih) / dh - 1;
        if (sx0 < 0) {
            sx0 = 0;
        }
        if (sy0 < 0) {
            sy0 = 0;
        }
        if (sx1 >= (LONG)iw) {
            sx1 = (LONG)iw - 1;
        }
        if (sy1 >= (LONG)ih) {
            sy1 = (LONG)ih - 1;
        }
        if (sx1 < sx0 || sy1 < sy0) {
            return;
        }
        src.MinX = (WORD)sx0;
        src.MinY = (WORD)sy0;
        src.MaxX = (WORD)sx1;
        src.MaxY = (WORD)sy1;
        srcPtr = &src;
        x0 = visL;
        y0 = visT;
        dw = visR - visL + 1;
        dh = visB - visT + 1;
    }

    dst.MinX = (WORD)x0;
    dst.MinY = (WORD)y0;
    dst.MaxX = (WORD)(x0 + dw - 1);
    dst.MaxY = (WORD)(y0 + dh - 1);

    tags[0].ti_Tag = MTIA_Screen;
    tags[0].ti_Data = (ULONG)app->screen;
    tags[1].ti_Tag = TAG_END;
    tags[1].ti_Data = 0;

    DrawMTImageA(rp, app->image, srcPtr, &dst, tags);
}

/*
 * Mid-decode paint: keep the final fit box, but only blit ReadyRows into the
 * top strip. Never scale a partial master to the full window height (that
 * made every MTEV_ROWS look like a stretched band).
 */
VOID
MVPaintProgress(struct MVApp *app)
{
    struct Window *w;
    struct RastPort *rp;
    struct Rectangle dst;
    struct Rectangle src;
    struct TagItem tags[3];
    LONG innerW;
    LONG innerH;
    LONG x0;
    LONG y0;
    LONG dw;
    LONG dh;
    LONG dhReady;
    ULONG iw;
    ULONG ih;
    ULONG ready;

    if (app == NULL || app->picWin == NULL || app->image == NULL) {
        return;
    }
    ready = app->image->mti_ReadyRows;
    if (ready == 0) {
        return;
    }
    iw = app->image->mti_Width;
    ih = app->image->mti_Height;
    if (iw == 0 || ih == 0) {
        return;
    }
    if (ready > ih) {
        ready = ih;
    }

    w = app->picWin;
    rp = w->RPort;
    innerW = (LONG)w->Width - (LONG)w->BorderLeft - (LONG)w->BorderRight;
    innerH = (LONG)w->Height - (LONG)w->BorderTop - (LONG)w->BorderBottom;
    if (innerW < 1 || innerH < 1) {
        return;
    }

    /* Fit box for the *final* image size (layout stable while decoding). */
    if (iw * (ULONG)innerH > ih * (ULONG)innerW) {
        dw = innerW;
        dh = (LONG)((ih * (ULONG)innerW) / iw);
    } else {
        dh = innerH;
        dw = (LONG)((iw * (ULONG)innerH) / ih);
    }
    if (dw < 1) {
        dw = 1;
    }
    if (dh < 1) {
        dh = 1;
    }
    dhReady = (LONG)((ready * (ULONG)dh) / ih);
    if (dhReady < 1) {
        dhReady = 1;
    }

    x0 = (LONG)w->BorderLeft + (innerW - dw) / 2;
    y0 = (LONG)w->BorderTop + (innerH - dh) / 2;

    /* Clear once; progressive strip paints over the top. */
    SetAPen(rp, 0);
    RectFill(rp,
        w->BorderLeft, w->BorderTop,
        w->Width - w->BorderRight - 1,
        w->Height - w->BorderBottom - 1);

    src.MinX = 0;
    src.MinY = 0;
    src.MaxX = (WORD)(iw - 1);
    src.MaxY = (WORD)(ready - 1);
    dst.MinX = (WORD)x0;
    dst.MinY = (WORD)y0;
    dst.MaxX = (WORD)(x0 + dw - 1);
    dst.MaxY = (WORD)(y0 + dhReady - 1);

    tags[0].ti_Tag = MTIA_Screen;
    tags[0].ti_Data = (ULONG)app->screen;
    tags[1].ti_Tag = TAG_END;
    tags[1].ti_Data = 0;
    DrawMTImageA(rp, app->image, &src, &dst, tags);
}
