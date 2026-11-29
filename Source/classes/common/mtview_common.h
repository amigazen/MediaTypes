/*
 * mtview_common.h - Shared load / paint helpers for mediatype.image and
 * mediatype.gadget. Keeps decode + DrawMTImageA aspect/zoom logic in one place.
 */

#ifndef MTVIEW_COMMON_H
#define MTVIEW_COMMON_H

#include <exec/types.h>
#include <graphics/gfx.h>
#include <intuition/intuition.h>
#include <intuition/classusr.h>

#include <libraries/mtimage.h>

#define MTVC_ZOOM_FIT     0
#define MTVC_ZOOM_ACTUAL  1
#define MTVC_ZOOM_CUSTOM  2

#define MTVC_ZOOM_MIN     25L
#define MTVC_ZOOM_MAX     800L
#define MTVC_ZOOM_STEP    25L

/*
 * Content owned / referenced by a BOOPSI image or gadget instance.
 * Path and file buffer live on the heap (never stack) for Intuition safety.
 */
struct MTViewContent
{
    Object          *mvc_Object;
    struct MTImage  *mvc_Image;
    APTR             mvc_FileData;
    ULONG            mvc_FileLen;
    STRPTR           mvc_Path;
    LONG             mvc_OwnObject;  /* DisposeMTObject on unload */
    LONG             mvc_OwnImage;   /* ReleaseMTImage on unload */
    LONG             mvc_OwnFile;    /* FreeVec file buffer on unload */
    LONG             mvc_ZoomMode;
    LONG             mvc_ZoomPct;
    LONG             mvc_PanX;
    LONG             mvc_PanY;
    ULONG            mvc_NativeW;    /* intrinsic size for scalable */
    ULONG            mvc_NativeH;
    LONG             mvc_Scalable;
    LONG             mvc_FastScale;  /* stretch instead of re-decode */
};

VOID MTViewInit(struct MTViewContent *vc);
VOID MTViewUnload(struct MTViewContent *vc);

/* Load from disk path (copies path + file into heap). */
LONG MTViewLoadFile(struct MTViewContent *vc, STRPTR path);

/* Attach an existing object; ObtainMTImage. Does not own the object. */
LONG MTViewAttachObject(struct MTViewContent *vc, Object *o);

/* Attach a caller-owned MTImage (not released on unload). */
LONG MTViewAttachImage(struct MTViewContent *vc, struct MTImage *img);

/* Load from a memory buffer. If ownCopy is TRUE, buffer is duplicated. */
LONG MTViewLoadMemory(struct MTViewContent *vc, APTR data, ULONG len,
    STRPTR name, LONG ownCopy);

VOID MTViewClampZoom(struct MTViewContent *vc);
VOID MTViewZoomIn(struct MTViewContent *vc);
VOID MTViewZoomOut(struct MTViewContent *vc);
VOID MTViewFit(struct MTViewContent *vc);
VOID MTViewActual(struct MTViewContent *vc);
VOID MTViewSetFastScale(struct MTViewContent *vc, LONG fast);
/* Re-decode scalable content at outW x outH (uses retained file buffer). */
LONG MTViewRerasterize(struct MTViewContent *vc, LONG outW, LONG outH);

/*
 * Paint into (left,top,width,height). Erases the box unless transparent.
 * screen is passed to DrawMTImageA as MTIA_Screen (may be NULL).
 */
VOID MTViewPaint(struct RastPort *rp, struct MTViewContent *vc,
    LONG left, LONG top, LONG width, LONG height,
    struct Screen *screen, LONG transparent);

#endif /* MTVIEW_COMMON_H */
