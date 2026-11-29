/*
 * mv_view.c - Preview-style zoom / rotate / flip / save / export.
 *
 * Zoom is a view-only transform. Rotate and flip rewrite the MTImage
 * master in place so Save / Export write the edited pixels. Conversion
 * between picture MIME types uses ConvertMTPictureA (same GID_PICTURE).
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <intuition/intuition.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/utility.h>
#include <proto/mediatypes.h>
#include <string.h>
#include <stdio.h>

#include <libraries/mediatypesclass.h>
#include <libraries/mtimage.h>
#include <libraries/conversionclass.h>
#include <libraries/jpegmediatype.h>
#include "mediaview.h"

static ULONG
mv_bpp(ULONG fmt)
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

static VOID
mv_refresh_after_edit(struct MVApp *app)
{
    if (app == NULL || app->image == NULL) {
        return;
    }
    app->imgW = app->image->mti_Width;
    app->imgH = app->image->mti_Height;
    app->imgPixFmt = app->image->mti_PixFmt;
    app->dirty = TRUE;
    MVSetPictureTitle(app);
    MVPaintPicture(app);
}

VOID
MVResetView(struct MVApp *app)
{
    if (app == NULL) {
        return;
    }
    app->zoomMode = MV_ZOOM_FIT;
    app->zoomPct = 100;
    app->dirty = FALSE;
}

VOID
MVZoomIn(struct MVApp *app)
{
    LONG pct;

    if (app == NULL) {
        return;
    }
    if (app->zoomMode == MV_ZOOM_FIT || app->zoomMode == MV_ZOOM_ACTUAL) {
        app->zoomPct = 100;
    }
    pct = app->zoomPct + MV_ZOOM_STEP;
    if (pct > MV_ZOOM_MAX) {
        pct = MV_ZOOM_MAX;
    }
    app->zoomPct = pct;
    app->zoomMode = MV_ZOOM_CUSTOM;
    MVSetPictureTitle(app);
    MVPaintPicture(app);
}

VOID
MVZoomOut(struct MVApp *app)
{
    LONG pct;

    if (app == NULL) {
        return;
    }
    if (app->zoomMode == MV_ZOOM_FIT || app->zoomMode == MV_ZOOM_ACTUAL) {
        app->zoomPct = 100;
    }
    pct = app->zoomPct - MV_ZOOM_STEP;
    if (pct < MV_ZOOM_MIN) {
        pct = MV_ZOOM_MIN;
    }
    app->zoomPct = pct;
    app->zoomMode = MV_ZOOM_CUSTOM;
    MVSetPictureTitle(app);
    MVPaintPicture(app);
}

VOID
MVZoomActual(struct MVApp *app)
{
    if (app == NULL) {
        return;
    }
    app->zoomMode = MV_ZOOM_ACTUAL;
    app->zoomPct = 100;
    MVSetPictureTitle(app);
    MVPaintPicture(app);
}

VOID
MVZoomFit(struct MVApp *app)
{
    if (app == NULL) {
        return;
    }
    app->zoomMode = MV_ZOOM_FIT;
    MVSetPictureTitle(app);
    MVPaintPicture(app);
}

/*
 * Rotate 90 degrees. clockwise TRUE = CW, FALSE = CCW.
 * Remaps master into a temporary buffer, then SetMTImageGeometryA +
 * WriteMTImageRowsA so the library owns the new master.
 */
LONG
MVRotate(struct MVApp *app, LONG clockwise)
{
    struct MTImage *img;
    UBYTE *src;
    UBYTE *dst;
    ULONG bpp;
    ULONG ow;
    ULONG oh;
    ULONG nw;
    ULONG nh;
    ULONG x;
    ULONG y;
    ULONG dx;
    ULONG dy;
    LONG rc;

    if (app == NULL || app->image == NULL || app->image->mti_Master == NULL) {
        return FALSE;
    }
    img = app->image;
    bpp = mv_bpp(img->mti_PixFmt);
    if (bpp == 0) {
        return FALSE;
    }
    ow = img->mti_Width;
    oh = img->mti_Height;
    if (ow == 0 || oh == 0) {
        return FALSE;
    }
    nw = oh;
    nh = ow;
    src = (UBYTE *)img->mti_Master;
    dst = (UBYTE *)AllocVec(nw * nh * bpp, MEMF_PUBLIC);
    if (dst == NULL) {
        MVReportError(app, "Out of memory for rotate");
        return FALSE;
    }

    for (y = 0; y < oh; y++) {
        for (x = 0; x < ow; x++) {
            if (clockwise) {
                /* (x,y) -> (oh-1-y, x) */
                dx = oh - 1 - y;
                dy = x;
            } else {
                /* (x,y) -> (y, ow-1-x) */
                dx = y;
                dy = ow - 1 - x;
            }
            CopyMem(src + (y * ow + x) * bpp,
                dst + (dy * nw + dx) * bpp, bpp);
        }
    }

    rc = SetMTImageGeometryA(img, nw, nh, img->mti_PixFmt);
    if (rc != MTERROR_OK) {
        FreeVec(dst);
        MVReportError(app, "SetMTImageGeometry failed");
        return FALSE;
    }
    rc = WriteMTImageRowsA(img, 0, nh, dst, nw * bpp);
    FreeVec(dst);
    if (rc != MTERROR_OK) {
        MVReportError(app, "WriteMTImageRows failed");
        return FALSE;
    }
    mv_refresh_after_edit(app);
    return TRUE;
}

LONG
MVFlip(struct MVApp *app, LONG horizontal)
{
    struct MTImage *img;
    UBYTE *row;
    UBYTE *tmp;
    UBYTE *line;
    UBYTE *top;
    UBYTE *bot;
    ULONG bpp;
    ULONG w;
    ULONG h;
    ULONG y;
    ULONG x;
    ULONG bpr;

    if (app == NULL || app->image == NULL || app->image->mti_Master == NULL) {
        return FALSE;
    }
    img = app->image;
    bpp = mv_bpp(img->mti_PixFmt);
    w = img->mti_Width;
    h = img->mti_Height;
    if (bpp == 0 || w == 0 || h == 0) {
        return FALSE;
    }
    bpr = w * bpp;
    tmp = (UBYTE *)AllocVec(4, MEMF_PUBLIC);
    if (tmp == NULL) {
        MVReportError(app, "Out of memory for flip");
        return FALSE;
    }

    if (horizontal) {
        for (y = 0; y < h; y++) {
            row = (UBYTE *)img->mti_Master + y * bpr;
            for (x = 0; x < w / 2; x++) {
                CopyMem(row + x * bpp, tmp, bpp);
                CopyMem(row + (w - 1 - x) * bpp, row + x * bpp, bpp);
                CopyMem(tmp, row + (w - 1 - x) * bpp, bpp);
            }
        }
    } else {
        line = (UBYTE *)AllocVec(bpr, MEMF_PUBLIC);
        if (line == NULL) {
            FreeVec(tmp);
            MVReportError(app, "Out of memory for flip");
            return FALSE;
        }
        for (y = 0; y < h / 2; y++) {
            top = (UBYTE *)img->mti_Master + y * bpr;
            bot = (UBYTE *)img->mti_Master + (h - 1 - y) * bpr;
            CopyMem(top, line, bpr);
            CopyMem(bot, top, bpr);
            CopyMem(line, bot, bpr);
        }
        FreeVec(line);
    }
    FreeVec(tmp);
    mv_refresh_after_edit(app);
    return TRUE;
}

static VOID
mv_set_export_mime_from_path(struct MVApp *app, STRPTR path)
{
    STRPTR ext;

    if (app == NULL || path == NULL) {
        return;
    }
    ext = FilePart(path);
    if (ext != NULL) {
        ext = (STRPTR)strrchr((char *)ext, '.');
    }
    if (ext == NULL) {
        return;
    }
    if (Stricmp(ext, ".png") == 0) {
        strcpy((char *)app->exportMime, "image/png");
    } else if (Stricmp(ext, ".jpg") == 0 || Stricmp(ext, ".jpeg") == 0) {
        strcpy((char *)app->exportMime, "image/jpeg");
    }
}

static STRPTR
mv_default_export_name(struct MVApp *app, STRPTR destMime)
{
    STRPTR base;
    STRPTR dot;
    ULONG len;

    if (app == NULL) {
        return NULL;
    }
    base = FilePart(app->path);
    if (base == NULL || base[0] == '\0') {
        base = (STRPTR)"untitled";
    }
    strncpy((char *)app->nameBuf, (char *)base, sizeof(app->nameBuf) - 1);
    app->nameBuf[sizeof(app->nameBuf) - 1] = '\0';
    dot = (STRPTR)strrchr((char *)app->nameBuf, '.');
    if (dot != NULL) {
        *dot = '\0';
    }
    len = strlen((char *)app->nameBuf);
    if (destMime != NULL && Stricmp(destMime, "image/jpeg") == 0) {
        if (len + 5 < sizeof(app->nameBuf)) {
            strcat((char *)app->nameBuf, ".jpg");
        }
    } else {
        if (len + 5 < sizeof(app->nameBuf)) {
            strcat((char *)app->nameBuf, ".png");
        }
    }
    return app->nameBuf;
}

LONG
MVSaveNative(struct MVApp *app)
{
    STRPTR path;
    ULONG ok;

    if (app == NULL || app->object == NULL || app->image == NULL) {
        return FALSE;
    }
    path = MVAskSaveFile(app, "Save image",
        "#?.(png|jpg|jpeg)", FilePart(app->path));
    if (path == NULL) {
        return FALSE;
    }
    ok = SaveMTObject(app->object, app->picWin, NULL, path, MTWM_RAW, FALSE,
        TAG_END);
    MVDebug(app, "SaveMTObject('%s') -> %lu", path, ok);
    if (!ok) {
        MVReportError(app, "Save failed");
        FreeVec(path);
        return FALSE;
    }
    strncpy((char *)app->path, (char *)path, sizeof(app->path) - 1);
    app->path[sizeof(app->path) - 1] = '\0';
    app->dirty = FALSE;
    FreeVec(path);
    MVSetPictureTitle(app);
    return TRUE;
}

LONG
MVExportAs(struct MVApp *app)
{
    STRPTR path;
    STRPTR defName;
    Object *dest;
    ULONG ok;
    struct EasyStruct es;
    LONG choice;
    struct TagItem tags[3];

    if (app == NULL || app->object == NULL || app->image == NULL) {
        return FALSE;
    }

    es.es_StructSize = sizeof(struct EasyStruct);
    es.es_Flags = 0;
    es.es_Title = MV_NAME;
    es.es_TextFormat = "Export format:";
    es.es_GadgetFormat = "PNG|JPEG|Cancel";
    choice = EasyRequest(app->picWin, &es, NULL);
    if (choice == 0) {
        return FALSE;
    }
    if (choice == 1) {
        strcpy((char *)app->exportMime, "image/png");
    } else {
        strcpy((char *)app->exportMime, "image/jpeg");
    }

    defName = mv_default_export_name(app, app->exportMime);
    path = MVAskSaveFile(app, "Export image",
        "#?.(png|jpg|jpeg)", defName);
    if (path == NULL) {
        return FALSE;
    }
    mv_set_export_mime_from_path(app, path);

    if (app->mimeBuf[0] != '\0' &&
        Stricmp(app->mimeBuf, app->exportMime) == 0) {
        ok = SaveMTObject(app->object, app->picWin, NULL, path, MTWM_RAW,
            FALSE, TAG_END);
        MVDebug(app, "Export same MIME SaveMTObject -> %lu", ok);
    } else {
        dest = ConvertMTPicture(app->object, app->exportMime, TAG_END);
        MVDebug(app, "ConvertMTPicture(%s) -> %08lx", app->exportMime,
            (ULONG)dest);
        if (dest == NULL) {
            MVReportError(app, "Conversion not available");
            FreeVec(path);
            return FALSE;
        }
        if (Stricmp(app->exportMime, "image/jpeg") == 0) {
            tags[0].ti_Tag = MTJPEG_Quality;
            tags[0].ti_Data = 85;
            tags[1].ti_Tag = TAG_END;
            tags[1].ti_Data = 0;
            ok = SaveMTObjectA(dest, app->picWin, NULL, path, MTWM_RAW, FALSE,
                tags);
        } else {
            ok = SaveMTObject(dest, app->picWin, NULL, path, MTWM_RAW, FALSE,
                TAG_END);
        }
        DisposeMTObject(dest);
        MVDebug(app, "Export SaveMTObject -> %lu", ok);
    }

    if (!ok) {
        MVReportError(app, "Export failed");
        FreeVec(path);
        return FALSE;
    }
    FreeVec(path);
    return TRUE;
}
