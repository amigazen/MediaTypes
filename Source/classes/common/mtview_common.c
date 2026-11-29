/*
 * mtview_common.c - Decode + aspect-fit / zoom paint for Reaction controls.
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <graphics/gfxmacros.h>
#include <proto/exec.h>
#include <mediatypes/mt_amiga.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/mediatypes.h>
#include <libraries/mediatypes.h>
#include <libraries/mediatypesclass.h>
#include <libraries/mtimage.h>

#include <mtview_common.h>

/* MediaTypesBase / DOSBase come from startup.c + proto headers. */

VOID
MTViewInit(struct MTViewContent *vc)
{
    if (vc == NULL) {
        return;
    }
    vc->mvc_Object = NULL;
    vc->mvc_Image = NULL;
    vc->mvc_FileData = NULL;
    vc->mvc_FileLen = 0;
    vc->mvc_Path = NULL;
    vc->mvc_OwnObject = FALSE;
    vc->mvc_OwnImage = FALSE;
    vc->mvc_OwnFile = FALSE;
    vc->mvc_ZoomMode = MTVC_ZOOM_FIT;
    vc->mvc_ZoomPct = 100;
    vc->mvc_PanX = 0;
    vc->mvc_PanY = 0;
    vc->mvc_NativeW = 0;
    vc->mvc_NativeH = 0;
    vc->mvc_Scalable = FALSE;
    vc->mvc_FastScale = FALSE;
}

VOID
MTViewUnload(struct MTViewContent *vc)
{
    if (vc == NULL) {
        return;
    }
    if (vc->mvc_OwnImage && vc->mvc_Image != NULL) {
        ReleaseMTImage(vc->mvc_Image);
    }
    vc->mvc_Image = NULL;
    vc->mvc_OwnImage = FALSE;

    if (vc->mvc_OwnObject && vc->mvc_Object != NULL) {
        DisposeMTObject(vc->mvc_Object);
    }
    vc->mvc_Object = NULL;
    vc->mvc_OwnObject = FALSE;

    if (vc->mvc_OwnFile && vc->mvc_FileData != NULL) {
        FreeVec(vc->mvc_FileData);
    }
    vc->mvc_FileData = NULL;
    vc->mvc_FileLen = 0;
    vc->mvc_OwnFile = FALSE;

    if (vc->mvc_Path != NULL) {
        FreeVec(vc->mvc_Path);
        vc->mvc_Path = NULL;
    }

    vc->mvc_PanX = 0;
    vc->mvc_PanY = 0;
    vc->mvc_NativeW = 0;
    vc->mvc_NativeH = 0;
    vc->mvc_Scalable = FALSE;
}

static STRPTR
mtview_dup_path(STRPTR path)
{
    STRPTR copy;
    ULONG len;

    if (path == NULL) {
        return NULL;
    }
    len = (ULONG)MT_StrLen((char *)path) + 1;
    copy = (STRPTR)AllocVec(len, MEMF_PUBLIC | MEMF_CLEAR);
    if (copy != NULL) {
        CopyMem(path, copy, len);
    }
    return copy;
}

/*
 * Sync decode for BOOPSI gadgets (must finish before OM_NEW/layout returns).
 * Standalone viewers (MediaView) use async SubmitMTJob + GetMTEvent instead.
 */
static LONG
mtview_decode(struct MTViewContent *vc)
{
    struct MTJob *job;
    struct MTImage *img;
    LONG err;

    if (vc == NULL || vc->mvc_Object == NULL || MediaTypesBase == NULL) {
        return FALSE;
    }

    job = SubmitMTJob(
        MTJA_Object, vc->mvc_Object,
        MTJA_Sync, TRUE,
        TAG_END);
    if (job == NULL) {
        return FALSE;
    }
    err = job->mtj_Error;
    if (MediaTypesBase->lib_Version > 51 ||
        (MediaTypesBase->lib_Version == 51 &&
         MediaTypesBase->lib_Revision >= 1)) {
        FreeMTJob(job);
    }
    if (err != MTERROR_OK) {
        return FALSE;
    }

    img = ObtainMTImage(vc->mvc_Object, TAG_END);
    if (img == NULL || img->mti_Width == 0 || img->mti_Master == NULL) {
        if (img != NULL) {
            ReleaseMTImage(img);
        }
        return FALSE;
    }
    vc->mvc_Image = img;
    vc->mvc_OwnImage = TRUE;
    vc->mvc_ZoomMode = MTVC_ZOOM_FIT;
    vc->mvc_ZoomPct = 100;
    vc->mvc_PanX = 0;
    vc->mvc_PanY = 0;
    if (vc->mvc_NativeW == 0) {
        vc->mvc_NativeW = img->mti_Width;
        vc->mvc_NativeH = img->mti_Height;
    }
    {
        ULONG scal;

        scal = FALSE;
        GetMTAttrs(vc->mvc_Object, MTA_Scalable, &scal, TAG_END);
        vc->mvc_Scalable = (LONG)scal;
    }
    return TRUE;
}

VOID
MTViewSetFastScale(struct MTViewContent *vc, LONG fast)
{
    if (vc == NULL) {
        return;
    }
    vc->mvc_FastScale = fast ? TRUE : FALSE;
}

LONG
MTViewRerasterize(struct MTViewContent *vc, LONG outW, LONG outH)
{
    Object *o;
    struct MTJob *job;
    struct MTImage *img;
    LONG err;

    if (vc == NULL || vc->mvc_FileData == NULL || vc->mvc_FileLen == 0) {
        return FALSE;
    }
    if (!vc->mvc_Scalable || vc->mvc_FastScale) {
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
    if (vc->mvc_Image != NULL &&
        (LONG)vc->mvc_Image->mti_Width >= outW - 2 &&
        (LONG)vc->mvc_Image->mti_Width <= outW + 2 &&
        (LONG)vc->mvc_Image->mti_Height >= outH - 2 &&
        (LONG)vc->mvc_Image->mti_Height <= outH + 2) {
        return TRUE;
    }

    if (vc->mvc_OwnImage && vc->mvc_Image != NULL) {
        ReleaseMTImage(vc->mvc_Image);
    }
    vc->mvc_Image = NULL;
    vc->mvc_OwnImage = FALSE;
    if (vc->mvc_OwnObject && vc->mvc_Object != NULL) {
        DisposeMTObject(vc->mvc_Object);
    }
    vc->mvc_Object = NULL;
    vc->mvc_OwnObject = FALSE;

    o = NewMTObject(NULL,
        MTA_SourceType, MTST_MEMORY,
        MTA_SourceAddress, vc->mvc_FileData,
        MTA_SourceSize, vc->mvc_FileLen,
        MTA_Name, vc->mvc_Path != NULL ? vc->mvc_Path : (STRPTR)"",
        TAG_END);
    if (o == NULL) {
        return FALSE;
    }
    vc->mvc_Object = o;
    vc->mvc_OwnObject = TRUE;

    job = SubmitMTJob(
        MTJA_Object, o,
        MTJA_Sync, TRUE,
        MTJA_OutWidth, (ULONG)outW,
        MTJA_OutHeight, (ULONG)outH,
        TAG_END);
    if (job == NULL) {
        return FALSE;
    }
    err = job->mtj_Error;
    if (MediaTypesBase->lib_Version > 51 ||
        (MediaTypesBase->lib_Version == 51 &&
         MediaTypesBase->lib_Revision >= 1)) {
        FreeMTJob(job);
    }
    if (err != MTERROR_OK) {
        return FALSE;
    }

    img = ObtainMTImage(o, TAG_END);
    if (img == NULL || img->mti_Width == 0 || img->mti_Master == NULL) {
        if (img != NULL) {
            ReleaseMTImage(img);
        }
        return FALSE;
    }
    vc->mvc_Image = img;
    vc->mvc_OwnImage = TRUE;
    return TRUE;
}

LONG
MTViewLoadFile(struct MTViewContent *vc, STRPTR path)
{
    BPTR fh;
    APTR data;
    LONG n;
    ULONG len;
    Object *o;
    STRPTR pathCopy;

    if (vc == NULL || path == NULL || path[0] == '\0') {
        return FALSE;
    }
    if (MediaTypesBase == NULL) {
        return FALSE;
    }

    MTViewUnload(vc);

    pathCopy = mtview_dup_path(path);
    if (pathCopy == NULL) {
        return FALSE;
    }

    fh = Open(pathCopy, MODE_OLDFILE);
    if (fh == 0) {
        FreeVec(pathCopy);
        return FALSE;
    }
    Seek(fh, 0, OFFSET_END);
    len = (ULONG)Seek(fh, 0, OFFSET_CURRENT);
    Seek(fh, 0, OFFSET_BEGINNING);
    if (len == 0 || len > 16UL * 1024UL * 1024UL) {
        Close(fh);
        FreeVec(pathCopy);
        return FALSE;
    }
    data = AllocVec(len, MEMF_PUBLIC);
    if (data == NULL) {
        Close(fh);
        FreeVec(pathCopy);
        return FALSE;
    }
    n = Read(fh, data, (LONG)len);
    Close(fh);
    if (n <= 0) {
        FreeVec(data);
        FreeVec(pathCopy);
        return FALSE;
    }
    len = (ULONG)n;

    o = NewMTObject(NULL,
        MTA_SourceType, MTST_MEMORY,
        MTA_SourceAddress, data,
        MTA_SourceSize, len,
        MTA_Name, pathCopy,
        TAG_END);
    if (o == NULL) {
        FreeVec(data);
        FreeVec(pathCopy);
        return FALSE;
    }

    vc->mvc_Path = pathCopy;
    vc->mvc_FileData = data;
    vc->mvc_FileLen = len;
    vc->mvc_OwnFile = TRUE;
    vc->mvc_Object = o;
    vc->mvc_OwnObject = TRUE;

    if (!mtview_decode(vc)) {
        MTViewUnload(vc);
        return FALSE;
    }
    return TRUE;
}

LONG
MTViewAttachObject(struct MTViewContent *vc, Object *o)
{
    if (vc == NULL || o == NULL || MediaTypesBase == NULL) {
        return FALSE;
    }
    MTViewUnload(vc);
    vc->mvc_Object = o;
    vc->mvc_OwnObject = FALSE;
    if (!mtview_decode(vc)) {
        vc->mvc_Object = NULL;
        return FALSE;
    }
    return TRUE;
}

LONG
MTViewAttachImage(struct MTViewContent *vc, struct MTImage *img)
{
    if (vc == NULL || img == NULL) {
        return FALSE;
    }
    MTViewUnload(vc);
    vc->mvc_Image = img;
    vc->mvc_OwnImage = FALSE;
    vc->mvc_Object = img->mti_Object;
    vc->mvc_OwnObject = FALSE;
    vc->mvc_ZoomMode = MTVC_ZOOM_FIT;
    vc->mvc_ZoomPct = 100;
    vc->mvc_PanX = 0;
    vc->mvc_PanY = 0;
    return TRUE;
}

LONG
MTViewLoadMemory(struct MTViewContent *vc, APTR data, ULONG len,
    STRPTR name, LONG ownCopy)
{
    APTR buf;
    Object *o;
    STRPTR pathCopy;

    if (vc == NULL || data == NULL || len == 0 || MediaTypesBase == NULL) {
        return FALSE;
    }

    MTViewUnload(vc);

    pathCopy = NULL;
    if (name != NULL) {
        pathCopy = mtview_dup_path(name);
    }

    buf = data;
    if (ownCopy) {
        buf = AllocVec(len, MEMF_PUBLIC);
        if (buf == NULL) {
            if (pathCopy != NULL) {
                FreeVec(pathCopy);
            }
            return FALSE;
        }
        CopyMem(data, buf, len);
    }

    o = NewMTObject(NULL,
        MTA_SourceType, MTST_MEMORY,
        MTA_SourceAddress, buf,
        MTA_SourceSize, len,
        MTA_Name, pathCopy != NULL ? pathCopy : (STRPTR)"memory",
        TAG_END);
    if (o == NULL) {
        if (ownCopy) {
            FreeVec(buf);
        }
        if (pathCopy != NULL) {
            FreeVec(pathCopy);
        }
        return FALSE;
    }

    vc->mvc_Path = pathCopy;
    vc->mvc_FileData = buf;
    vc->mvc_FileLen = len;
    vc->mvc_OwnFile = ownCopy ? TRUE : FALSE;
    vc->mvc_Object = o;
    vc->mvc_OwnObject = TRUE;

    if (!mtview_decode(vc)) {
        MTViewUnload(vc);
        return FALSE;
    }
    return TRUE;
}

VOID
MTViewClampZoom(struct MTViewContent *vc)
{
    if (vc == NULL) {
        return;
    }
    if (vc->mvc_ZoomPct < MTVC_ZOOM_MIN) {
        vc->mvc_ZoomPct = MTVC_ZOOM_MIN;
    }
    if (vc->mvc_ZoomPct > MTVC_ZOOM_MAX) {
        vc->mvc_ZoomPct = MTVC_ZOOM_MAX;
    }
}

VOID
MTViewZoomIn(struct MTViewContent *vc)
{
    if (vc == NULL) {
        return;
    }
    if (vc->mvc_ZoomMode == MTVC_ZOOM_FIT) {
        vc->mvc_ZoomMode = MTVC_ZOOM_CUSTOM;
        vc->mvc_ZoomPct = 100;
    } else if (vc->mvc_ZoomMode == MTVC_ZOOM_ACTUAL) {
        vc->mvc_ZoomMode = MTVC_ZOOM_CUSTOM;
        vc->mvc_ZoomPct = 100;
    }
    vc->mvc_ZoomPct += MTVC_ZOOM_STEP;
    MTViewClampZoom(vc);
}

VOID
MTViewZoomOut(struct MTViewContent *vc)
{
    if (vc == NULL) {
        return;
    }
    if (vc->mvc_ZoomMode == MTVC_ZOOM_FIT) {
        vc->mvc_ZoomMode = MTVC_ZOOM_CUSTOM;
        vc->mvc_ZoomPct = 100;
    } else if (vc->mvc_ZoomMode == MTVC_ZOOM_ACTUAL) {
        vc->mvc_ZoomMode = MTVC_ZOOM_CUSTOM;
        vc->mvc_ZoomPct = 100;
    }
    vc->mvc_ZoomPct -= MTVC_ZOOM_STEP;
    MTViewClampZoom(vc);
}

VOID
MTViewFit(struct MTViewContent *vc)
{
    if (vc == NULL) {
        return;
    }
    vc->mvc_ZoomMode = MTVC_ZOOM_FIT;
    vc->mvc_PanX = 0;
    vc->mvc_PanY = 0;
}

VOID
MTViewActual(struct MTViewContent *vc)
{
    if (vc == NULL) {
        return;
    }
    vc->mvc_ZoomMode = MTVC_ZOOM_ACTUAL;
    vc->mvc_ZoomPct = 100;
    vc->mvc_PanX = 0;
    vc->mvc_PanY = 0;
}

VOID
MTViewPaint(struct RastPort *rp, struct MTViewContent *vc,
    LONG left, LONG top, LONG width, LONG height,
    struct Screen *screen, LONG transparent)
{
    struct MTImage *img;
    struct Rectangle src;
    struct Rectangle dst;
    struct Rectangle *srcPtr;
    struct TagItem tags[2];
    ULONG iw;
    ULONG ih;
    LONG dw;
    LONG dh;
    LONG x0;
    LONG y0;
    LONG pct;
    LONG clipL;
    LONG clipT;
    LONG clipR;
    LONG clipB;
    LONG visL;
    LONG visT;
    LONG visR;
    LONG visB;
    LONG sx0;
    LONG sy0;
    LONG sx1;
    LONG sy1;

    if (rp == NULL || vc == NULL || width < 1 || height < 1) {
        return;
    }

    if (!transparent) {
        SetAPen(rp, 0);
        RectFill(rp, left, top, left + width - 1, top + height - 1);
    }

    img = vc->mvc_Image;
    if (img == NULL || img->mti_Master == NULL ||
        img->mti_Width == 0 || img->mti_Height == 0) {
        return;
    }

    iw = (vc->mvc_NativeW != 0) ? vc->mvc_NativeW : img->mti_Width;
    ih = (vc->mvc_NativeH != 0) ? vc->mvc_NativeH : img->mti_Height;
    srcPtr = NULL;

    if (vc->mvc_ZoomMode == MTVC_ZOOM_FIT) {
        if (iw * (ULONG)height > ih * (ULONG)width) {
            dw = width;
            dh = (LONG)((ih * (ULONG)width) / iw);
        } else {
            dh = height;
            dw = (LONG)((iw * (ULONG)height) / ih);
        }
        if (dw < 1) {
            dw = 1;
        }
        if (dh < 1) {
            dh = 1;
        }
    } else {
        pct = (vc->mvc_ZoomMode == MTVC_ZOOM_ACTUAL) ? 100L : vc->mvc_ZoomPct;
        if (pct < MTVC_ZOOM_MIN) {
            pct = MTVC_ZOOM_MIN;
        }
        if (pct > MTVC_ZOOM_MAX) {
            pct = MTVC_ZOOM_MAX;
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

    if (vc->mvc_Scalable && !vc->mvc_FastScale) {
        if (MTViewRerasterize(vc, dw, dh)) {
            img = vc->mvc_Image;
            if (img != NULL) {
                iw = img->mti_Width;
                ih = img->mti_Height;
                dw = (LONG)iw;
                dh = (LONG)ih;
            }
        }
    }

    x0 = left + (width - dw) / 2 + vc->mvc_PanX;
    y0 = top + (height - dh) / 2 + vc->mvc_PanY;

    if (vc->mvc_ZoomMode != MTVC_ZOOM_FIT || dw > width || dh > height) {
        clipL = left;
        clipT = top;
        clipR = left + width - 1;
        clipB = top + height - 1;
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

    /* Clip FIT draws that pan outside the box. */
    if (srcPtr == NULL) {
        clipL = left;
        clipT = top;
        clipR = left + width - 1;
        clipB = top + height - 1;
        if (x0 > clipR || y0 > clipB ||
            x0 + dw - 1 < clipL || y0 + dh - 1 < clipT) {
            return;
        }
        if (x0 < clipL || y0 < clipT ||
            x0 + dw - 1 > clipR || y0 + dh - 1 > clipB) {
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
            if (sx1 >= sx0 && sy1 >= sy0) {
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
        }
    }

    dst.MinX = (WORD)x0;
    dst.MinY = (WORD)y0;
    dst.MaxX = (WORD)(x0 + dw - 1);
    dst.MaxY = (WORD)(y0 + dh - 1);

    tags[0].ti_Tag = MTIA_Screen;
    tags[0].ti_Data = (ULONG)screen;
    tags[1].ti_Tag = TAG_END;
    tags[1].ti_Data = 0;

    DrawMTImageA(rp, img, srcPtr, &dst, tags);
}
