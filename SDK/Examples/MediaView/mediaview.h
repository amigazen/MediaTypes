/*
 * mediaview.h - MediaView (SDK example): MultiView-style picture + metadata
 * viewer built on mediatypes.library instead of datatypes.library.
 *
 * Menus: File (open/save/export/quit), View (zoom/flip/metadata),
 * Media (mediatype-specific: Fast Scale, re-rasterize, about).
 * Keyboard shortcuts match the menu command keys.
 */

#ifndef MEDIAVIEW_H
#define MEDIAVIEW_H

#include <exec/types.h>
#include <exec/libraries.h>
#include <intuition/intuition.h>
#include <graphics/gfx.h>
#include <graphics/text.h>
#include <libraries/asl.h>
#include <workbench/workbench.h>
#include <workbench/startup.h>

#include <libraries/mediatypes.h>
#include <libraries/mediatypesclass.h>
#include <libraries/mtimage.h>
#include <libraries/mtinterface.h>
#include <libraries/metadataclass.h>
#include <libraries/conversionclass.h>
#include <intuition/classusr.h>

#define MV_NAME         "MediaView"
#define MV_VERSTRING    "$VER: MediaView 51.3 (14.11.2026)"

#define MV_PIC_IDCMP \
    (IDCMP_CLOSEWINDOW | IDCMP_REFRESHWINDOW | IDCMP_NEWSIZE | \
     IDCMP_SIZEVERIFY | IDCMP_VANILLAKEY | IDCMP_MENUPICK)

#define MV_META_IDCMP \
    (IDCMP_CLOSEWINDOW | IDCMP_REFRESHWINDOW | IDCMP_NEWSIZE | \
     IDCMP_VANILLAKEY | IDCMP_RAWKEY)

/* Scratch / persistent strings live in MVApp — never pass stack buffers
 * to Intuition (SetWindowTitles keeps the pointer) or reuse large stack
 * arrays for formatting. */

#define MV_INFO_MAX     64
#define MV_LINE_MAX     256
#define MV_TITLE_MAX    280
#define MV_VAL_MAX      200

/* View zoom modes (macOS Preview-like). */
#define MV_ZOOM_FIT     0
#define MV_ZOOM_ACTUAL  1
#define MV_ZOOM_CUSTOM  2

#define MV_ZOOM_MIN     25L
#define MV_ZOOM_MAX     800L
#define MV_ZOOM_STEP    25L

struct MVApp
{
    struct Screen          *screen;       /* public screen (not owned) */
    struct Window          *picWin;
    struct Window          *metaWin;
    struct Menu            *menus;
    APTR                    visInfo;

    Object                 *object;
    struct MTPictureIface  *picIface;
    struct MTMetadataIface *metaIface;
    struct MTImage         *image;
    struct List            *metaList;

    UBYTE                   path[256];
    UBYTE                   status[160];  /* shown in picture window */
    UBYTE                   picTitle[MV_TITLE_MAX]; /* SetWindowTitles ptr */
    UBYTE                   dbgBuf[MV_LINE_MAX];
    UBYTE                   lineBuf[MV_LINE_MAX];
    UBYTE                   valBuf[MV_VAL_MAX];
    UBYTE                   idBuf[8];
    UBYTE                   nameBuf[256]; /* NameFromLock / ASL build */
    UBYTE                   infoLine[MV_INFO_MAX][160]; /* synthetic meta */
    UBYTE                   mimeBuf[64];  /* primary MIME of loaded object */
    UBYTE                   exportMime[64];
    LONG                    infoCount;

    APTR                    fileData;     /* owned memory for MTST_MEMORY */
    ULONG                   fileLen;
    ULONG                   imgW;
    ULONG                   imgH;
    ULONG                   imgPixFmt;
    ULONG                   nativeW;      /* intrinsic size (pre-layout raster) */
    ULONG                   nativeH;
    LONG                    scalable;     /* MTNF_SCALABLE / vector */
    LONG                    fastScale;    /* stretch instead of re-rasterize */
    LONG                    sizing;       /* IDCMP_SIZEVERIFY active */
    LONG                    metaTop;      /* first visible metadata line */
    LONG                    metaLines;    /* infoCount + ListMTMetadata */
    LONG                    metaListCount;
    LONG                    going;

    /* Preview-style view transform (mutates MTImage master for rotate/flip). */
    LONG                    zoomMode;     /* MV_ZOOM_* */
    LONG                    zoomPct;      /* 25..800 when CUSTOM / ACTUAL */
    LONG                    dirty;        /* pixels edited since load */

    /* Async decode: low-priority MTDecode worker + progressive paint. */
    struct MsgPort         *jobPort;
    struct MTJob           *job;
    LONG                    decoding;     /* TRUE until MTEV_COMPLETE/ERROR */
    ULONG                   lastPaintRows; /* throttle mid-decode remaps */
};

/* mediaview.c */
LONG MVOpenLibs(void);
VOID MVCloseLibs(void);
LONG MVLoadFile(struct MVApp *app, STRPTR path);
VOID MVUnload(struct MVApp *app);
VOID MVEventLoop(struct MVApp *app);
VOID MVHandleJobEvent(struct MVApp *app, struct MTEvent *ev);
VOID MVAbortDecode(struct MVApp *app);
VOID MVReportError(struct MVApp *app, STRPTR msg);
VOID MVDebug(struct MVApp *app, STRPTR fmt, ...);

/* mv_picture.c */
LONG MVOpenPictureWindow(struct MVApp *app);
VOID MVClosePictureWindow(struct MVApp *app);
VOID MVPaintPicture(struct MVApp *app);
/* Progressive: blit only ReadyRows into the top of the fit box (no stretch). */
VOID MVPaintProgress(struct MVApp *app);
VOID MVSetPictureTitle(struct MVApp *app);
/* Re-decode scalable content at layout size (no-op if FastScale). */
LONG MVRerasterize(struct MVApp *app, LONG outW, LONG outH);
VOID MVToggleFastScale(struct MVApp *app);

/* mv_meta.c */
LONG MVOpenMetaWindow(struct MVApp *app);
VOID MVCloseMetaWindow(struct MVApp *app);
VOID MVPaintMeta(struct MVApp *app);
VOID MVRefreshMetaList(struct MVApp *app);
VOID MVMetaScroll(struct MVApp *app, LONG delta);

/* mv_file.c */
STRPTR MVAskFile(struct MVApp *app);
STRPTR MVAskSaveFile(struct MVApp *app, STRPTR title, STRPTR pattern,
    STRPTR initialFile);
LONG MVPathFromWB(struct MVApp *app, struct WBStartup *wb);

/* mv_view.c — zoom / rotate / flip / save / export */
VOID MVResetView(struct MVApp *app);
VOID MVZoomIn(struct MVApp *app);
VOID MVZoomOut(struct MVApp *app);
VOID MVZoomActual(struct MVApp *app);
VOID MVZoomFit(struct MVApp *app);
LONG MVRotate(struct MVApp *app, LONG clockwise);
LONG MVFlip(struct MVApp *app, LONG horizontal);
LONG MVSaveNative(struct MVApp *app);
LONG MVExportAs(struct MVApp *app);

/* mv_menu.c — File / View / Media */
LONG MVCreateMenus(struct MVApp *app);
VOID MVFreeMenus(struct MVApp *app);
LONG MVAttachMenus(struct MVApp *app);
VOID MVUpdateMenus(struct MVApp *app);
VOID MVHandleMenuPick(struct MVApp *app, UWORD code);

#endif /* MEDIAVIEW_H */
