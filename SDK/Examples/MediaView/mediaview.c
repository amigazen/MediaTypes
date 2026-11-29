/*
 * mediaview.c - MediaView main.
 *
 * A small MultiView-inspired utility: one window shows the picture
 * (via MTIID_PICTURE), a second lists metadata (via MTIID_METADATA).
 * Opens PNG/JPEG/… through mediatypes.library + flat .mediatype codecs.
 *
 * Usage:
 *   MediaView FILE
 *   MediaView                 ; ASL requester
 *   (Workbench: drop a file on the icon)
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <exec/libraries.h>
#include <dos/dos.h>
#include <dos/rdargs.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <graphics/gfxbase.h>
#include <libraries/asl.h>
#include <workbench/startup.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/utility.h>
#include <proto/asl.h>
#include <proto/gadtools.h>
#include <proto/mediatypes.h>
#include <stdarg.h>
#include <string.h>
#include <stdio.h>

#include "mediaview.h"

struct IntuitionBase *IntuitionBase;
struct GfxBase *GfxBase;
struct Library *UtilityBase;
struct Library *AslBase;
struct Library *GadToolsBase;
struct Library *MediaTypesBase;

/* DOSBase / SysBase come from LIB:c.o — do not define them here. */

static const char *mv_template = "FILE,PUBSCREEN/K";

static const char verstag[] = MV_VERSTRING;

/* Debug trace to the process Output() (Shell stdout). Run from a Shell. */
VOID
MVDebug(struct MVApp *app, STRPTR fmt, ...)
{
    va_list ap;
    UBYTE *buf;
    static UBYTE s_dbg[MV_LINE_MAX];

    if (fmt == NULL) {
        return;
    }
    /* Prefer app-owned buffer; static only when app is unavailable. */
    if (app != NULL) {
        buf = app->dbgBuf;
    } else {
        buf = s_dbg;
    }
    va_start(ap, fmt);
    vsprintf((char *)buf, (char *)fmt, ap);
    va_end(ap);
    buf[MV_LINE_MAX - 1] = '\0';
    Printf("%s\n", buf);
    Flush(Output());
}

LONG
MVOpenLibs(void)
{
    IntuitionBase = (struct IntuitionBase *)OpenLibrary("intuition.library", 39);
    GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 39);
    UtilityBase = OpenLibrary("utility.library", 37);
    AslBase = OpenLibrary("asl.library", 37);
    GadToolsBase = OpenLibrary("gadtools.library", 37);
    MediaTypesBase = OpenLibrary("mediatypes.library", 51);
    if (IntuitionBase == NULL || GfxBase == NULL || UtilityBase == NULL ||
        GadToolsBase == NULL || MediaTypesBase == NULL) {
        return FALSE;
    }
    return TRUE;
}

VOID
MVCloseLibs(void)
{
    if (MediaTypesBase != NULL) {
        CloseLibrary(MediaTypesBase);
        MediaTypesBase = NULL;
    }
    if (GadToolsBase != NULL) {
        CloseLibrary(GadToolsBase);
        GadToolsBase = NULL;
    }
    if (AslBase != NULL) {
        CloseLibrary(AslBase);
        AslBase = NULL;
    }
    if (UtilityBase != NULL) {
        CloseLibrary(UtilityBase);
        UtilityBase = NULL;
    }
    if (GfxBase != NULL) {
        CloseLibrary((struct Library *)GfxBase);
        GfxBase = NULL;
    }
    if (IntuitionBase != NULL) {
        CloseLibrary((struct Library *)IntuitionBase);
        IntuitionBase = NULL;
    }
}

VOID
MVReportError(struct MVApp *app, STRPTR msg)
{
    struct EasyStruct es;

    if (msg == NULL) {
        return;
    }
    MVDebug(app, "ERROR: %s", msg);
    if (IntuitionBase == NULL) {
        return;
    }
    es.es_StructSize = sizeof(struct EasyStruct);
    es.es_Flags = 0;
    es.es_Title = MV_NAME;
    es.es_TextFormat = "%s";
    es.es_GadgetFormat = "OK";
    EasyRequest((app != NULL) ? app->picWin : NULL, &es, NULL, msg);
}

/*
 * Abort an in-flight async decode and wait briefly for MTEV_COMPLETE/ERROR
 * so FreeMTJob can release the BOOPSI decoder on this task.
 */
VOID
MVAbortDecode(struct MVApp *app)
{
    struct MTEvent *ev;
    ULONG spins;

    if (app == NULL || app->job == NULL) {
        return;
    }
    MVDebug(app, "MVAbortDecode job=%08lx", (ULONG)app->job);
    AbortMTJob(app->job);
    spins = 0;
    while (app->job != NULL && spins < 500UL) {
        if (app->jobPort != NULL) {
            while ((ev = GetMTEvent(app->jobPort)) != NULL) {
                if (ev->mte_Type == MTEV_COMPLETE ||
                    ev->mte_Type == MTEV_ERROR) {
                    FreeMTJob(app->job);
                    app->job = NULL;
                    app->decoding = FALSE;
                }
                ReplyMTEvent(ev);
            }
        }
        if (app->job == NULL) {
            break;
        }
        /* Worker may still be in a palette pass — yield. */
        Delay(1);
        spins++;
    }
    if (app->job != NULL) {
        /* Last resort: free anyway (iface Close already done by worker). */
        FreeMTJob(app->job);
        app->job = NULL;
        app->decoding = FALSE;
    }
}

VOID
MVUnload(struct MVApp *app)
{
    if (app == NULL) {
        return;
    }
    MVDebug(app, "MVUnload: object=%08lx image=%08lx metaList=%08lx",
        (ULONG)app->object, (ULONG)app->image, (ULONG)app->metaList);
    MVAbortDecode(app);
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
    if (app->fileData != NULL) {
        FreeVec(app->fileData);
        app->fileData = NULL;
        app->fileLen = 0;
    }
    app->imgW = 0;
    app->imgH = 0;
    app->imgPixFmt = 0;
    app->nativeW = 0;
    app->nativeH = 0;
    app->scalable = FALSE;
    app->sizing = FALSE;
    /* fastScale kept across reloads so the user preference sticks. */
    app->metaTop = 0;
    app->metaLines = 0;
    app->metaListCount = 0;
    app->infoCount = 0;
    app->mimeBuf[0] = '\0';
    app->exportMime[0] = '\0';
    app->lastPaintRows = 0;
    MVResetView(app);
}

/* Finish UI after a successful async decode (metadata, titles, paint). */
static VOID
mv_finish_load(struct MVApp *app)
{
    struct MTImage *img;
    struct MediaType *mt;
    STRPTR base;
    STRPTR ext;

    if (app == NULL || app->object == NULL) {
        return;
    }
    img = app->image;
    if (img == NULL) {
        img = ObtainMTImage(app->object, TAG_END);
        app->image = img;
    }
    if (img == NULL || img->mti_Width == 0 || img->mti_Master == NULL) {
        MVReportError(app, "ObtainMTImage: no pixel master");
        MVUnload(app);
        return;
    }
    app->imgW = img->mti_Width;
    app->imgH = img->mti_Height;
    app->imgPixFmt = img->mti_PixFmt;
    if (app->nativeW == 0) {
        app->nativeW = img->mti_Width;
        app->nativeH = img->mti_Height;
    }
    {
        ULONG scal;

        scal = FALSE;
        GetMTAttrs(app->object, MTA_Scalable, &scal, TAG_END);
        app->scalable = (LONG)scal;
    }
    MVResetView(app);

    mt = NULL;
    GetMTAttrs(app->object, MTA_MediaType, (ULONG *)&mt, TAG_END);
    app->mimeBuf[0] = '\0';
    if (mt != NULL && mt->mtn_Header != NULL) {
        base = mt->mtn_Header->mth_BaseName;
        if (base != NULL) {
            if (Stricmp(base, "png") == 0) {
                strcpy((char *)app->mimeBuf, "image/png");
            } else if (Stricmp(base, "jpeg") == 0) {
                strcpy((char *)app->mimeBuf, "image/jpeg");
            } else if (Stricmp(base, "gif") == 0) {
                strcpy((char *)app->mimeBuf, "image/gif");
            } else if (Stricmp(base, "webp") == 0) {
                strcpy((char *)app->mimeBuf, "image/webp");
            } else if (Stricmp(base, "svg") == 0) {
                strcpy((char *)app->mimeBuf, "image/svg+xml");
                app->scalable = TRUE;
            }
        }
    }
    if (app->mimeBuf[0] == '\0') {
        ext = FilePart(app->path);
        if (ext != NULL) {
            ext = (STRPTR)strrchr((char *)ext, '.');
        }
        if (ext != NULL) {
            if (Stricmp(ext, ".png") == 0) {
                strcpy((char *)app->mimeBuf, "image/png");
            } else if (Stricmp(ext, ".jpg") == 0 ||
                       Stricmp(ext, ".jpeg") == 0) {
                strcpy((char *)app->mimeBuf, "image/jpeg");
            } else if (Stricmp(ext, ".gif") == 0) {
                strcpy((char *)app->mimeBuf, "image/gif");
            } else if (Stricmp(ext, ".webp") == 0) {
                strcpy((char *)app->mimeBuf, "image/webp");
            } else if (Stricmp(ext, ".svg") == 0) {
                strcpy((char *)app->mimeBuf, "image/svg+xml");
                app->scalable = TRUE;
            }
        }
    }
    MVDebug(app, "source MIME='%s' scalable=%ld fastScale=%ld",
        app->mimeBuf, app->scalable, app->fastScale);
    MVRefreshMetaList(app);
    MVSetPictureTitle(app);
    MVPaintPicture(app);
    MVPaintMeta(app);
    MVUpdateMenus(app);
    MVDebug(app, "=== MVLoadFile OK (async complete) ===");
}

VOID
MVHandleJobEvent(struct MVApp *app, struct MTEvent *ev)
{
    struct MTImage *img;

    if (app == NULL || ev == NULL) {
        return;
    }
    if (app->job != NULL && ev->mte_Job != NULL && ev->mte_Job != app->job) {
        ReplyMTEvent(ev);
        return;
    }
    switch (ev->mte_Type) {
    case MTEV_HEADER:
        MVDebug(app, "MTEV_HEADER %lux%lu", ev->mte_Width, ev->mte_Height);
        if (app->image == NULL && app->object != NULL) {
            img = ObtainMTImage(app->object, TAG_END);
            app->image = img;
        }
        if (app->image != NULL) {
            app->imgW = app->image->mti_Width;
            app->imgH = app->image->mti_Height;
            app->imgPixFmt = app->image->mti_PixFmt;
            if (app->nativeW == 0) {
                app->nativeW = app->imgW;
                app->nativeH = app->imgH;
            }
            MVResetView(app);
            MVSetPictureTitle(app);
        }
        break;
    case MTEV_ROWS:
        /*
         * Do not full-fit remap on every band — that stretched ReadyRows to
         * the whole window (~100 heavy draws). Title always; paint at most
         * a few progressive reveals (top strip only).
         */
        if (app->image != NULL && app->image->mti_ReadyRows > 0) {
            ULONG ready;
            ULONG h;
            ULONG step;

            ready = app->image->mti_ReadyRows;
            h = app->image->mti_Height;
            app->imgW = app->image->mti_Width;
            app->imgH = h;
            sprintf((char *)app->status, "Decoding… %lu/%lu", ready, h);
            MVSetPictureTitle(app);
            step = h / 4UL;
            if (step < 64UL) {
                step = 64UL;
            }
            if (ready >= h ||
                ready >= app->lastPaintRows + step) {
                MVDebug(app, "MTEV_ROWS paint ready=%lu", ready);
                MVPaintProgress(app);
                app->lastPaintRows = ready;
            }
        }
        break;
    case MTEV_COMPLETE:
        MVDebug(app, "MTEV_COMPLETE");
        if (app->job != NULL) {
            FreeMTJob(app->job);
            app->job = NULL;
        }
        app->decoding = FALSE;
        app->lastPaintRows = 0;
        app->status[0] = '\0';
        mv_finish_load(app);
        break;
    case MTEV_ERROR:
        MVDebug(app, "MTEV_ERROR %ld", ev->mte_Error);
        if (app->job != NULL) {
            FreeMTJob(app->job);
            app->job = NULL;
        }
        app->decoding = FALSE;
        MVReportError(app, "Decode failed");
        MVUnload(app);
        break;
    default:
        break;
    }
    ReplyMTEvent(ev);
}

/*
 * Load: read file into memory, NewMTObject MTST_MEMORY, SubmitMTJob async
 * (Visible, ReplyPort). Progressive paint via MTEV_* in the event loop.
 */
LONG
MVLoadFile(struct MVApp *app, STRPTR path)
{
    BPTR fh;
    Object *o;
    struct MTJob *job;
    APTR data;
    ULONG len;
    LONG n;
    LONG err;
    ULONG ifbits;

    if (app == NULL || path == NULL || path[0] == '\0') {
        MVDebug(app, "MVLoadFile: bad args app=%08lx path=%08lx",
            (ULONG)app, (ULONG)path);
        return FALSE;
    }

    MVDebug(app, "=== MVLoadFile '%s' ===", path);
    MVUnload(app);
    strncpy((char *)app->path, (char *)path, sizeof(app->path) - 1);
    app->path[sizeof(app->path) - 1] = '\0';

    MVDebug(app, "mediatypes.library %ld.%ld at %08lx",
        (LONG)MediaTypesBase->lib_Version,
        (LONG)MediaTypesBase->lib_Revision,
        (ULONG)MediaTypesBase);

    fh = Open(app->path, MODE_OLDFILE);
    if (fh == 0) {
        MVReportError(app, "Open() failed");
        MVDebug(app, "Open IoErr=%ld", IoErr());
        return FALSE;
    }
    Seek(fh, 0, OFFSET_END);
    len = (ULONG)Seek(fh, 0, OFFSET_CURRENT);
    Seek(fh, 0, OFFSET_BEGINNING);
    MVDebug(app, "file size %lu bytes", len);
    if (len == 0 || len > 16UL * 1024UL * 1024UL) {
        Close(fh);
        MVReportError(app, "file size is 0 or >16MB");
        return FALSE;
    }
    data = AllocVec(len, MEMF_PUBLIC);
    if (data == NULL) {
        Close(fh);
        MVReportError(app, "AllocVec failed");
        return FALSE;
    }
    n = Read(fh, data, (LONG)len);
    Close(fh);
    MVDebug(app, "Read got %ld (want %lu) sig=%02lx %02lx %02lx %02lx",
        n, len,
        (ULONG)((UBYTE *)data)[0], (ULONG)((UBYTE *)data)[1],
        (ULONG)((UBYTE *)data)[2], (ULONG)((UBYTE *)data)[3]);
    if (n <= 0) {
        FreeVec(data);
        MVReportError(app, "Read failed");
        return FALSE;
    }
    len = (ULONG)n;
    app->fileData = data;
    app->fileLen = len;

    MVDebug(app, "calling NewMTObject MTST_MEMORY...");
    o = NewMTObject(NULL,
        MTA_SourceType, MTST_MEMORY,
        MTA_SourceAddress, data,
        MTA_SourceSize, len,
        MTA_Name, app->path,
        TAG_END);
    MVDebug(app, "NewMTObject -> %08lx IoErr=%ld", (ULONG)o, IoErr());
    if (o == NULL) {
        MVReportError(app, "NewMTObject failed (codec missing?)");
        MVUnload(app);
        return FALSE;
    }
    app->object = o;
    {
        ULONG bn, mtname;

        bn = 0;
        mtname = 0;
        GetMTAttrs(o,
            MTA_BaseName, &bn,
            MTA_Name, &mtname,
            TAG_END);
        MVDebug(app, "  BaseName='%s' Name='%s'",
            bn ? (char *)bn : "(null)",
            mtname ? (char *)mtname : "(null)");
    }

    ifbits = 0;
    GetMTAttrs(o, MTA_SupportedInterfaces, &ifbits, TAG_END);
    MVDebug(app, "MTA_SupportedInterfaces=0x%08lx", ifbits);

    if (MediaTypesBase->lib_Version > 51 ||
        (MediaTypesBase->lib_Version == 51 &&
         MediaTypesBase->lib_Revision >= 1)) {
        MVDebug(app, "GetMTInterfaceA PICTURE...");
        app->picIface = (struct MTPictureIface *)GetMTInterfaceA(o,
            MTIID_PICTURE, NULL);
        MVDebug(app, "  picIface=%08lx flags=%08lx",
            (ULONG)app->picIface,
            app->picIface ? app->picIface->mpic_If.mif_Flags : 0UL);
        app->metaIface = (struct MTMetadataIface *)GetMTInterfaceA(o,
            MTIID_METADATA, NULL);
        MVDebug(app, "  metaIface=%08lx", (ULONG)app->metaIface);
    } else {
        MVDebug(app, "library < 51.1 — skip GetMTInterfaceA");
    }

    if (app->jobPort == NULL) {
        app->jobPort = CreateMsgPort();
        if (app->jobPort == NULL) {
            MVReportError(app, "CreateMsgPort failed");
            MVUnload(app);
            return FALSE;
        }
    }

    /*
     * Async decode on a low-priority MTDecode worker so the window stays
     * responsive. Events arrive on jobPort; FreeMTJob after COMPLETE/ERROR.
     */
    MVDebug(app, "SubmitMTJob async Visible...");
    job = SubmitMTJob(
        MTJA_Object, o,
        MTJA_Sync, FALSE,
        MTJA_ReplyPort, app->jobPort,
        MTJA_Visible, TRUE,
        TAG_END);
    MVDebug(app, "SubmitMTJob -> %08lx", (ULONG)job);
    if (job == NULL) {
        MVReportError(app, "SubmitMTJob returned NULL");
        MVUnload(app);
        return FALSE;
    }
    /* Immediate failure (e.g. no decoder) is already DONE. */
    if (job->mtj_Flags & MTJF_DONE) {
        err = job->mtj_Error;
        MVDebug(app, "  immediate mtj_Error=%ld", err);
        FreeMTJob(job);
        /* Drain ERROR/COMPLETE already posted to jobPort. */
        if (app->jobPort != NULL) {
            struct MTEvent *ev;

            while ((ev = GetMTEvent(app->jobPort)) != NULL) {
                ReplyMTEvent(ev);
            }
        }
        if (err != MTERROR_OK) {
            MVReportError(app, "Decode failed");
            MVUnload(app);
            return FALSE;
        }
        mv_finish_load(app);
        return TRUE;
    }
    app->job = job;
    app->decoding = TRUE;
    app->lastPaintRows = 0;
    strcpy((char *)app->status, "Decoding…");
    MVSetPictureTitle(app);
    MVDebug(app, "=== MVLoadFile submitted (async) ===");
    return TRUE;
}

static VOID
mv_handle_pic_msg(struct MVApp *app, struct IntuiMessage *im)
{
    UWORD code;

    switch (im->Class) {
    case IDCMP_CLOSEWINDOW:
        app->going = FALSE;
        break;
    case IDCMP_REFRESHWINDOW:
        BeginRefresh(app->picWin);
        MVPaintPicture(app);
        EndRefresh(app->picWin, TRUE);
        break;
    case IDCMP_SIZEVERIFY:
        /* Live drag: stretch the current master; settle on NEWSIZE. */
        app->sizing = TRUE;
        MVPaintPicture(app);
        break;
    case IDCMP_NEWSIZE:
        app->sizing = FALSE;
        MVPaintPicture(app);
        break;
    case IDCMP_VANILLAKEY:
        code = im->Code;
        if (code == 'q' || code == 'Q' || code == 0x1B) {
            app->going = FALSE;
        } else if (code == 'x' || code == 'X') {
            MVToggleFastScale(app);
            MVUpdateMenus(app);
        } else if (code == 'o' || code == 'O') {
            STRPTR p;

            p = MVAskFile(app);
            if (p != NULL) {
                MVLoadFile(app, p);
                FreeVec(p);
                MVUpdateMenus(app);
            }
        } else if (code == 'm' || code == 'M') {
            if (app->metaWin == NULL) {
                if (MVOpenMetaWindow(app)) {
                    MVPaintMeta(app);
                }
            } else {
                MVCloseMetaWindow(app);
            }
            MVUpdateMenus(app);
        } else if (code == '+' || code == '=') {
            MVZoomIn(app);
        } else if (code == '-' || code == '_') {
            MVZoomOut(app);
        } else if (code == '0') {
            MVZoomActual(app);
        } else if (code == '1' || code == 'f' || code == 'F') {
            MVZoomFit(app);
        } else if (code == ']') {
            MVRotate(app, TRUE);
        } else if (code == '[') {
            MVRotate(app, FALSE);
        } else if (code == 'h' || code == 'H') {
            MVFlip(app, TRUE);
        } else if (code == 'v' || code == 'V') {
            MVFlip(app, FALSE);
        } else if (code == 's' || code == 'S') {
            MVSaveNative(app);
        } else if (code == 'e' || code == 'E') {
            MVExportAs(app);
        }
        break;
    case IDCMP_MENUPICK:
        MVHandleMenuPick(app, im->Code);
        break;
    default:
        break;
    }
}

/*
 * Meta close must not CloseWindow while this IntuiMessage is still
 * unreplied — Intuition frees the port (and the message) in CloseWindow.
 * Handlers only set *doClose; the event loop Replies first, then closes.
 */
static VOID
mv_handle_meta_msg(struct MVApp *app, struct IntuiMessage *im, LONG *doClose)
{
    UWORD code;

    if (doClose != NULL) {
        *doClose = FALSE;
    }
    switch (im->Class) {
    case IDCMP_CLOSEWINDOW:
        if (doClose != NULL) {
            *doClose = TRUE;
        }
        break;
    case IDCMP_REFRESHWINDOW:
        if (app->metaWin != NULL) {
            BeginRefresh(app->metaWin);
            MVPaintMeta(app);
            EndRefresh(app->metaWin, TRUE);
        }
        break;
    case IDCMP_NEWSIZE:
        MVPaintMeta(app);
        break;
    case IDCMP_VANILLAKEY:
        code = im->Code;
        if (code == 'q' || code == 'Q' || code == 0x1B) {
            if (doClose != NULL) {
                *doClose = TRUE;
            }
        } else if (code == 'u' || code == 'U') {
            MVMetaScroll(app, -1);
        } else if (code == 'd' || code == 'D') {
            MVMetaScroll(app, 1);
        }
        break;
    case IDCMP_RAWKEY:
        /* Cursor up 0x4C / down 0x4D */
        if (im->Code == 0x4C) {
            MVMetaScroll(app, -1);
        } else if (im->Code == 0x4D) {
            MVMetaScroll(app, 1);
        }
        break;
    default:
        break;
    }
}

VOID
MVEventLoop(struct MVApp *app)
{
    struct IntuiMessage *im;
    struct MTEvent *ev;
    ULONG sigs;
    ULONG picMask;
    ULONG metaMask;
    ULONG jobMask;
    ULONG got;
    LONG closeMeta;

    app->going = TRUE;
    while (app->going) {
        picMask = 0;
        metaMask = 0;
        jobMask = 0;
        if (app->picWin != NULL) {
            picMask = 1UL << app->picWin->UserPort->mp_SigBit;
        }
        if (app->metaWin != NULL) {
            metaMask = 1UL << app->metaWin->UserPort->mp_SigBit;
        }
        if (app->jobPort != NULL) {
            jobMask = 1UL << app->jobPort->mp_SigBit;
        }
        sigs = picMask | metaMask | jobMask | SIGBREAKF_CTRL_C;
        got = Wait(sigs);
        if (got & SIGBREAKF_CTRL_C) {
            app->going = FALSE;
            break;
        }
        if (jobMask != 0 && (got & jobMask)) {
            while ((ev = GetMTEvent(app->jobPort)) != NULL) {
                MVHandleJobEvent(app, ev);
            }
        }
        if (app->picWin != NULL && (got & picMask)) {
            while ((im = (struct IntuiMessage *)GetMsg(app->picWin->UserPort))
                != NULL) {
                mv_handle_pic_msg(app, im);
                ReplyMsg((struct Message *)im);
            }
        }
        if (app->metaWin != NULL && (got & metaMask)) {
            while ((im = (struct IntuiMessage *)GetMsg(app->metaWin->UserPort))
                != NULL) {
                closeMeta = FALSE;
                mv_handle_meta_msg(app, im, &closeMeta);
                ReplyMsg((struct Message *)im);
                if (closeMeta) {
                    MVCloseMetaWindow(app);
                    MVUpdateMenus(app);
                    break;
                }
            }
        }
    }
}

int
main(int argc, char **argv)
{
    struct MVApp app;
    struct RDArgs *rdargs;
    LONG opts[2];
    STRPTR pubname;
    STRPTR asked;
    LONG ok;

    /* Keep $VER visible to Version / Search — referenced so it is linked. */
    if (verstag[0] == '\0') {
        return RETURN_FAIL;
    }
    memset(&app, 0, sizeof(app));
    opts[0] = 0;
    opts[1] = 0;
    pubname = NULL;
    asked = NULL;
    rdargs = NULL;

    MVDebug(&app, "MediaView starting (argc=%ld)", (LONG)argc);

    if (!MVOpenLibs()) {
        MVDebug(&app, "OpenLibs FAILED");
        PutStr("MediaView: need intuition/graphics/mediatypes.library 51+\n");
        MVCloseLibs();
        return RETURN_FAIL;
    }
    MVDebug(&app, "libs OK: Intuition=%08lx Gfx=%08lx MediaTypes=%08lx",
        (ULONG)IntuitionBase, (ULONG)GfxBase, (ULONG)MediaTypesBase);

    if (argc == 0) {
        MVDebug(&app, "Workbench startup");
        if (!MVPathFromWB(&app, (struct WBStartup *)argv)) {
            MVDebug(&app, "no WB arg — ASL");
            asked = MVAskFile(&app);
            if (asked != NULL) {
                strncpy((char *)app.path, (char *)asked, sizeof(app.path) - 1);
                FreeVec(asked);
            }
        }
        MVDebug(&app, "WB path='%s'", app.path);
    } else {
        rdargs = ReadArgs((STRPTR)mv_template, opts, NULL);
        MVDebug(&app, "ReadArgs -> %08lx", (ULONG)rdargs);
        if (rdargs != NULL) {
            if (opts[0] != 0) {
                strncpy((char *)app.path, (char *)opts[0],
                    sizeof(app.path) - 1);
                app.path[sizeof(app.path) - 1] = '\0';
            }
            pubname = (STRPTR)opts[1];
        } else if (argc > 1 && argv[1] != NULL) {
            strncpy((char *)app.path, argv[1], sizeof(app.path) - 1);
            app.path[sizeof(app.path) - 1] = '\0';
        }
        MVDebug(&app, "CLI path='%s' pubscreen='%s'",
            app.path, pubname ? pubname : (STRPTR)"(default)");
    }

    if (pubname != NULL && pubname[0] != '\0') {
        app.screen = LockPubScreen(pubname);
    } else {
        app.screen = LockPubScreen(NULL);
    }
    MVDebug(&app, "screen=%08lx", (ULONG)app.screen);
    if (app.screen == NULL) {
        MVDebug(&app, "LockPubScreen failed");
        if (rdargs != NULL) {
            FreeArgs(rdargs);
        }
        MVCloseLibs();
        return RETURN_FAIL;
    }

    if (app.path[0] == '\0') {
        MVDebug(&app, "empty path — ASL");
        asked = MVAskFile(&app);
        if (asked != NULL) {
            strncpy((char *)app.path, (char *)asked, sizeof(app.path) - 1);
            FreeVec(asked);
        }
        MVDebug(&app, "ASL path='%s'", app.path);
    }

    ok = MVOpenPictureWindow(&app);
    MVDebug(&app, "picWin=%08lx ok=%ld", (ULONG)app.picWin, ok);
    if (ok) {
        ok = MVAttachMenus(&app);
        MVDebug(&app, "menus ok=%ld", ok);
    }
    if (ok) {
        ok = MVOpenMetaWindow(&app);
        MVDebug(&app, "metaWin=%08lx ok=%ld", (ULONG)app.metaWin, ok);
        MVUpdateMenus(&app);
    }
    if (!ok) {
        MVDebug(&app, "window open failed");
        MVFreeMenus(&app);
        MVCloseMetaWindow(&app);
        MVClosePictureWindow(&app);
        UnlockPubScreen(NULL, app.screen);
        if (rdargs != NULL) {
            FreeArgs(rdargs);
        }
        MVCloseLibs();
        return RETURN_FAIL;
    }

    if (app.path[0] != '\0') {
        ok = MVLoadFile(&app, app.path);
        MVDebug(&app, "MVLoadFile returned %ld", ok);
    } else {
        MVDebug(&app, "no file to load");
    }
    MVPaintPicture(&app);
    MVPaintMeta(&app);
    MVUpdateMenus(&app);

    MVDebug(&app, "entering event loop");
    MVEventLoop(&app);
    MVDebug(&app, "event loop done");

    MVUnload(&app);
    if (app.jobPort != NULL) {
        DeleteMsgPort(app.jobPort);
        app.jobPort = NULL;
    }
    MVFreeMenus(&app);
    MVCloseMetaWindow(&app);
    MVClosePictureWindow(&app);
    UnlockPubScreen(NULL, app.screen);
    if (rdargs != NULL) {
        FreeArgs(rdargs);
    }
    MVCloseLibs();
    return RETURN_OK;
}
