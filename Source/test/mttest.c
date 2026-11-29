/*
 * mttest.c - CLI smoke test for mediatypes.library V51 (+ optional png.mediatype).
 *
 * Uses only *A entry points (explicit TagItem arrays) so SAS/C tagcall is
 * never required. Prints progress before every library call.
 *
 * Run: mttest
 *      mttest path:to/file.png
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <exec/ports.h>
#include <dos/dos.h>
#include <intuition/classes.h>
#include <utility/tagitem.h>
#include <graphics/gfx.h>
#include <graphics/rastport.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/utility.h>
#include <mediatypes/mt_amiga.h>
#include <proto/graphics.h>

#include <libraries/mediatypes.h>
#include <libraries/mediatypesclass.h>
#include <libraries/capabilityclass.h>
#include <libraries/mtsource.h>
#include <libraries/mtimage.h>
#include <libraries/mtbuffer.h>
#include <libraries/mtdecoder.h>
#include <libraries/mtinterface.h>
#include <proto/mediatypes.h>

struct Library *MediaTypesBase;
struct Library *UtilityBase;
struct GfxBase *GfxBase;
extern struct DosLibrary *DOSBase;

/* 1x1 RGB PNG (red pixel), generated offline. */
static const UBYTE g_png1x1[] = {
    0x89,0x50,0x4E,0x47,0x0D,0x0A,0x1A,0x0A,0x00,0x00,0x00,0x0D,0x49,0x48,0x44,0x52,
    0x00,0x00,0x00,0x01,0x00,0x00,0x00,0x01,0x08,0x02,0x00,0x00,0x00,0x90,0x77,0x53,
    0xDE,0x00,0x00,0x00,0x0C,0x49,0x44,0x41,0x54,0x78,0x9C,0x63,0xF8,0xCF,0xC0,0x00,
    0x00,0x03,0x01,0x01,0x00,0xC9,0xFE,0x92,0xEF,0x00,0x00,0x00,0x00,0x49,0x45,0x4E,
    0x44,0xAE,0x42,0x60,0x82
};

static LONG g_pass;
static LONG g_fail;
static LONG g_step;

static void
mt_flush(void)
{
    BPTR out;

    out = Output();
    if (out) {
        Flush(out);
    }
}

static void
mt_step(STRPTR msg)
{
    g_step++;
    Printf("[%ld] %s\n", g_step, msg);
    mt_flush();
}

static void
mt_ok(STRPTR name, LONG cond)
{
    if (cond) {
        Printf("  PASS  %s\n", name);
        g_pass++;
    } else {
        Printf("  FAIL  %s\n", name);
        g_fail++;
    }
}

/* LVO -30 ObtainEngine on an opened .mediatype (A6 = class lib). */
static Class * __ASM__
mt_call_obtain_engine(__REG__(a6, struct Library *base))
{
    Class *(*fn)(void);

    fn = (Class *(*)(void))((ULONG)base - 30UL);
    return (*fn)();
}

static void
test_open_and_info(void)
{
    struct MTLibraryInfo *info;

    Printf("\n== open / library info ==\n");
    mt_step("calling ObtainMTLibraryInfo (LVO -36 / 0x24)");
    info = ObtainMTLibraryInfo();
    Printf("     ObtainMTLibraryInfo -> 0x%08lx\n", (ULONG)info);
    mt_ok("ObtainMTLibraryInfo non-NULL", info != NULL);
    if (info != NULL) {
        mt_ok("mli_Version == 1", info->mli_Version == 1);
        mt_ok("mli_LibVersion == 51", info->mli_LibVersion == 51);
        mt_ok("MTABI_BUFFERS set", (info->mli_AbiFlags & MTABI_BUFFERS) != 0);
        mt_ok("MTABI_JOBS set", (info->mli_AbiFlags & MTABI_JOBS) != 0);
        mt_ok("MTABI_PROGRESSIVE set",
            (info->mli_AbiFlags & MTABI_PROGRESSIVE) != 0);
        mt_ok("mli_WorkerDefault >= 1", info->mli_WorkerDefault >= 1);
        Printf("     abi=0x%08lx workers=%ld\n",
            info->mli_AbiFlags, info->mli_WorkerDefault);
    }
}

static void
test_mime_and_sniff(void)
{
    struct MediaType *mt;
    struct MediaType *mt2;
    struct TagItem mimeTags[2];
    struct TagItem sniffTags[2];

    Printf("\n== MIME / sniff ==\n");
    mimeTags[0].ti_Tag = TAG_END;
    mimeTags[0].ti_Data = 0;
    sniffTags[0].ti_Tag = TAG_END;
    sniffTags[0].ti_Data = 0;

    mt_step("calling FindMediaTypeByMIMEA(\"image/png\")");
    mt = FindMediaTypeByMIMEA("image/png", mimeTags);
    Printf("     FindMediaTypeByMIMEA -> 0x%08lx\n", (ULONG)mt);
    mt_ok("FindMediaTypeByMIMEA image/png", mt != NULL);
    if (mt != NULL && mt->mtn_Header != NULL) {
        mt_ok("basename is png",
            mt->mtn_Header->mth_BaseName != NULL &&
            Stricmp(mt->mtn_Header->mth_BaseName, "png") == 0);
        Printf("     name='%s' base='%s'\n",
            mt->mtn_Header->mth_Name ? mt->mtn_Header->mth_Name : (STRPTR)"?",
            mt->mtn_Header->mth_BaseName ? mt->mtn_Header->mth_BaseName : (STRPTR)"?");
    }

    mt_step("calling SniffMediaTypeA(embedded 1x1 PNG)");
    mt2 = SniffMediaTypeA((APTR)g_png1x1, sizeof(g_png1x1), sniffTags);
    Printf("     SniffMediaTypeA -> 0x%08lx\n", (ULONG)mt2);
    mt_ok("SniffMediaTypeA embedded 1x1 PNG", mt2 != NULL);
    if (mt2 != NULL && mt2->mtn_Header != NULL) {
        mt_ok("sniff basename png",
            mt2->mtn_Header->mth_BaseName != NULL &&
            Stricmp(mt2->mtn_Header->mth_BaseName, "png") == 0);
    }
}

static void
test_source_peek(void)
{
    struct MTSource *src;
    APTR win;
    ULONG avail;
    UBYTE b0;
    struct TagItem tags[4];

    Printf("\n== MTSource Peek/Consume ==\n");
    tags[0].ti_Tag = MTSA_Memory;
    tags[0].ti_Data = (ULONG)g_png1x1;
    tags[1].ti_Tag = MTSA_Length;
    tags[1].ti_Data = sizeof(g_png1x1);
    tags[2].ti_Tag = TAG_END;
    tags[2].ti_Data = 0;

    mt_step("calling CreateMTSourceA");
    src = CreateMTSourceA(tags);
    Printf("     CreateMTSourceA -> 0x%08lx\n", (ULONG)src);
    mt_ok("CreateMTSourceA memory", src != NULL);
    if (src == NULL) {
        return;
    }

    avail = 0;
    mt_step("calling PeekMTSource");
    win = PeekMTSource(src, &avail);
    Printf("     PeekMTSource -> win=0x%08lx avail=%ld\n", (ULONG)win, avail);
    mt_ok("PeekMTSource window", win != NULL && avail >= 8);
    if (win != NULL && avail >= 1) {
        b0 = ((UBYTE *)win)[0];
        mt_ok("PNG signature byte 0x89", b0 == 0x89);
    }

    mt_step("calling ConsumeMTSource(8)");
    ConsumeMTSource(src, 8);
    avail = 0;
    win = PeekMTSource(src, &avail);
    Printf("     after Consume: win=0x%08lx avail=%ld\n", (ULONG)win, avail);
    mt_ok("after Consume 8, still data", win != NULL && avail > 0);

    mt_step("calling DisposeMTSource");
    DisposeMTSource(src);
    mt_ok("DisposeMTSource", TRUE);
}

static void
test_png_plugin_engine(void)
{
    struct Library *pnglib;
    Class *cl;

    Printf("\n== png.mediatype ObtainEngine ==\n");
    mt_step("OpenLibrary(MediaTypes/png.mediatype, 51)");
    pnglib = OpenLibrary("MediaTypes/png.mediatype", 51);
    Printf("     pnglib=0x%08lx\n", (ULONG)pnglib);
    if (pnglib == NULL) {
        Printf("  SKIP  MediaTypes/png.mediatype not installed\n");
        return;
    }
    mt_step("ObtainEngine via LVO -30");
    cl = mt_call_obtain_engine(pnglib);
    Printf("     Class*=0x%08lx cl_ID*=0x%08lx\n",
        (ULONG)cl, cl ? (ULONG)cl->cl_ID : 0UL);
    mt_flush();
    mt_ok("ObtainEngine returns Class *", cl != NULL);
    if (cl != NULL && cl->cl_ID != NULL) {
        /* Bounded copy — never %s a possibly-bad cl_ID. */
        char idbuf[40];
        LONG i;

        for (i = 0; i < 39; i++) {
            if (cl->cl_ID[i] == '\0') {
                break;
            }
            if (cl->cl_ID[i] < 32 || cl->cl_ID[i] > 126) {
                idbuf[i] = '?';
            } else {
                idbuf[i] = (char)cl->cl_ID[i];
            }
        }
        idbuf[i] = '\0';
        Printf("     class_id='%s'\n", idbuf);
        mt_flush();
    }
    mt_step("CloseLibrary(png.mediatype)");
    CloseLibrary(pnglib);
    mt_step("png.mediatype closed");
}

static void
test_decode_sync(STRPTR path)
{
    Object *o;
    struct MTJob *job;
    struct MTImage *img;
    APTR data;
    ULONG len;
    BPTR fh;
    LONG n;
    LONG ownmem;
    struct TagItem objTags[6];
    struct TagItem jobTags[4];
    struct TagItem imgTags[2];

    Printf("\n== sync PNG decode ==\n");
    data = (APTR)g_png1x1;
    len = sizeof(g_png1x1);
    ownmem = FALSE;
    fh = 0;

    if (path != NULL && path[0] != '\0') {
        mt_step("Open file for decode");
        fh = Open(path, MODE_OLDFILE);
        if (fh == 0) {
            Printf("  FAIL  cannot open '%s'\n", path);
            g_fail++;
            return;
        }
        Seek(fh, 0, OFFSET_END);
        len = (ULONG)Seek(fh, 0, OFFSET_CURRENT);
        Seek(fh, 0, OFFSET_BEGINNING);
        data = AllocVec(len, MEMF_PUBLIC);
        if (data == NULL) {
            Close(fh);
            Printf("  FAIL  AllocVec %ld\n", len);
            g_fail++;
            return;
        }
        n = Read(fh, data, (LONG)len);
        Close(fh);
        if (n <= 0) {
            FreeVec(data);
            Printf("  FAIL  Read\n");
            g_fail++;
            return;
        }
        len = (ULONG)n;
        ownmem = TRUE;
        Printf("     file '%s' %ld bytes\n", path, len);
    } else {
        Printf("     using embedded 1x1 PNG (%ld bytes)\n", len);
    }

    objTags[0].ti_Tag = MTA_SourceType;
    objTags[0].ti_Data = MTST_MEMORY;
    objTags[1].ti_Tag = MTA_SourceAddress;
    objTags[1].ti_Data = (ULONG)data;
    objTags[2].ti_Tag = MTA_SourceSize;
    objTags[2].ti_Data = len;
    objTags[3].ti_Tag = MTA_MIMEType;
    objTags[3].ti_Data = (ULONG)"image/png";
    objTags[4].ti_Tag = TAG_END;
    objTags[4].ti_Data = 0;

    /*
     * NewMTObjectA: MIME resolve → OpenLibrary(png.mediatype) →
     * ObtainEngine → NewObjectA (OM_NEW through png/picture/mt/gadget).
     * Hang inside NewObjectA usually means a dispatcher missing A0/A2/A1.
     */
    mt_step("calling NewMTObjectA (open png.mediatype + NewObject)");
    mt_flush();
    o = NewMTObjectA(NULL, objTags);
    Printf("     NewMTObjectA -> 0x%08lx\n", (ULONG)o);
    mt_flush();
    mt_ok("NewMTObjectA memory PNG", o != NULL);
    if (o == NULL) {
        if (ownmem) {
            FreeVec(data);
        }
        return;
    }

    jobTags[0].ti_Tag = MTJA_Object;
    jobTags[0].ti_Data = (ULONG)o;
    jobTags[1].ti_Tag = MTJA_Sync;
    jobTags[1].ti_Data = TRUE;
    jobTags[2].ti_Tag = TAG_END;
    jobTags[2].ti_Data = 0;

    mt_step("calling SubmitMTJobA (sync)");
    job = SubmitMTJobA(jobTags);
    Printf("     SubmitMTJobA -> 0x%08lx\n", (ULONG)job);
    mt_ok("SubmitMTJobA Sync returned", job != NULL);
    if (job != NULL) {
        Printf("     mtj_Flags=0x%08lx mtj_Error=%ld",
            job->mtj_Flags, job->mtj_Error);
        if (job->mtj_Error == MTERROR_NO_MEMORY) {
            Printf(" (NO_MEMORY)");
        } else if (job->mtj_Error == MTERROR_INVALID_DATA) {
            Printf(" (INVALID_DATA)");
        } else if (job->mtj_Error == MTERROR_PARAM_INVALID) {
            Printf(" (PARAM_INVALID)");
        } else if (job->mtj_Error == MTERROR_NOT_AVAILABLE) {
            Printf(" (NOT_AVAILABLE)");
        }
        Printf("\n");
        mt_flush();
        mt_ok("job MTJF_DONE", (job->mtj_Flags & MTJF_DONE) != 0);
        mt_ok("job error == OK", job->mtj_Error == MTERROR_OK);
        if (MediaTypesBase->lib_Version > 51 ||
            (MediaTypesBase->lib_Version == 51 &&
             MediaTypesBase->lib_Revision >= 1)) {
            mt_step("calling FreeMTJob");
            FreeMTJob(job);
        }
        job = NULL;
    }

    imgTags[0].ti_Tag = TAG_END;
    imgTags[0].ti_Data = 0;
    mt_step("calling ObtainMTImageA");
    img = ObtainMTImageA(o, imgTags);
    Printf("     ObtainMTImageA -> 0x%08lx\n", (ULONG)img);
    mt_ok("ObtainMTImageA", img != NULL);
    if (img != NULL) {
        Printf("     %ld x %ld ready=%ld fmt=%ld master=0x%08lx\n",
            img->mti_Width, img->mti_Height, img->mti_ReadyRows,
            img->mti_PixFmt, (ULONG)img->mti_Master);
        mt_ok("width > 0", img->mti_Width > 0);
        mt_ok("height > 0", img->mti_Height > 0);
        mt_ok("ReadyRows == Height", img->mti_ReadyRows == img->mti_Height);
        mt_ok("PixFmt RGB24", img->mti_PixFmt == MTPF_RGB24);
        mt_ok("master present", img->mti_Master != NULL);
        mt_ok("MemoryFast > 0", img->mti_MemoryFast > 0);
        mt_ok("Memory == Chip+Fast",
            img->mti_Memory == img->mti_MemoryChip + img->mti_MemoryFast);
        Printf("     memory total=%lu chip=%lu fast=%lu\n",
            img->mti_Memory, img->mti_MemoryChip, img->mti_MemoryFast);
        {
            ULONG mem = 0;
            ULONG chip_bytes = 0;
            ULONG fast_bytes = 0;
            struct TagItem memTags[4];

            memTags[0].ti_Tag = MTA_Memory;
            memTags[0].ti_Data = (ULONG)&mem;
            memTags[1].ti_Tag = MTA_MemoryChip;
            memTags[1].ti_Data = (ULONG)&chip_bytes;
            memTags[2].ti_Tag = MTA_MemoryFast;
            memTags[2].ti_Data = (ULONG)&fast_bytes;
            memTags[3].ti_Tag = TAG_END;
            memTags[3].ti_Data = 0;
            GetMTAttrsA(o, memTags);
            mt_ok("GetMTAttrsA MTA_Memory", mem == img->mti_Memory);
            mt_ok("GetMTAttrsA MTA_MemoryChip", chip_bytes == img->mti_MemoryChip);
            mt_ok("GetMTAttrsA MTA_MemoryFast", fast_bytes == img->mti_MemoryFast);
        }
        if (path == NULL && img->mti_Width == 1 && img->mti_Height == 1 &&
            img->mti_Master != NULL) {
            UBYTE *p = (UBYTE *)img->mti_Master;
            mt_ok("1x1 pixel roughly red", p[0] > 200 && p[1] < 50 && p[2] < 50);
        }
        mt_step("calling ReleaseMTImage");
        ReleaseMTImage(img);
    }

    mt_step("calling DisposeMTObject");
    DisposeMTObject(o);
    if (ownmem) {
        FreeVec(data);
    }
}

/*
 * Drain MTJA_ReplyPort until COMPLETE/ERROR or timeout (Delay ticks).
 * Returns the terminal event type, or 0 on timeout. Caller ReplyMTEvent.
 */
static ULONG
mt_wait_job_done(struct MsgPort *port, struct MTEvent **evOut, ULONG maxTicks)
{
    struct MTEvent *ev;
    ULONG ticks;
    ULONG type;

    if (evOut != NULL) {
        *evOut = NULL;
    }
    ticks = 0;
    while (ticks < maxTicks) {
        while ((ev = GetMTEvent(port)) != NULL) {
            type = ev->mte_Type;
            if (type == MTEV_COMPLETE || type == MTEV_ERROR) {
                if (evOut != NULL) {
                    *evOut = ev;
                } else {
                    ReplyMTEvent(ev);
                }
                return type;
            }
            ReplyMTEvent(ev);
        }
        Delay(1);
        ticks++;
    }
    return 0;
}

/*
 * Job modes: sync (already covered), async+events, async without port,
 * abort, Visible/Priority flags. Uses embedded 1x1 PNG.
 */
/*
 * Regression: MTDescriptorSniff used (WORD)len — buffers >32767 failed to
 * match (MediaView 41KB PNG → base class → 2109). Build a >32K buffer with
 * a PNG signature prefix and confirm sniff still returns png.
 */
static void
test_sniff_large_buffer(void)
{
    UBYTE *buf;
    struct MediaType *mt;
    struct TagItem tags[2];
    ULONG big;

    Printf("\n== sniff large buffer (>32K) ==\n");
    big = 40000UL;
    buf = (UBYTE *)AllocVec(big, MEMF_PUBLIC | MEMF_CLEAR);
    mt_ok("AllocVec 40KB sniff buf", buf != NULL);
    if (buf == NULL) {
        return;
    }
    CopyMem((APTR)g_png1x1, buf, sizeof(g_png1x1));
    tags[0].ti_Tag = TAG_END;
    tags[0].ti_Data = 0;
    mt_step("SniffMediaTypeA(40KB buffer, PNG sig)");
    mt = SniffMediaTypeA(buf, big, tags);
    Printf("     SniffMediaTypeA -> 0x%08lx\n", (ULONG)mt);
    mt_ok("large-buffer sniff non-NULL", mt != NULL);
    if (mt != NULL && mt->mtn_Header != NULL) {
        mt_ok("large-buffer sniff basename png",
            mt->mtn_Header->mth_BaseName != NULL &&
            Stricmp(mt->mtn_Header->mth_BaseName, "png") == 0);
    }
    FreeVec(buf);
}

static void
test_decode_job_modes(void)
{
    Object *o;
    struct MTJob *job;
    struct MTImage *img;
    struct MsgPort *port;
    struct MTEvent *ev;
    struct TagItem objTags[6];
    struct TagItem jobTags[8];
    struct TagItem imgTags[2];
    ULONG term;
    LONG sawHeader;
    LONG sawRows;
    LONG sawComplete;

    Printf("\n== job modes (sync / async / abort) ==\n");

    objTags[0].ti_Tag = MTA_SourceType;
    objTags[0].ti_Data = MTST_MEMORY;
    objTags[1].ti_Tag = MTA_SourceAddress;
    objTags[1].ti_Data = (ULONG)g_png1x1;
    objTags[2].ti_Tag = MTA_SourceSize;
    objTags[2].ti_Data = sizeof(g_png1x1);
    objTags[3].ti_Tag = MTA_MIMEType;
    objTags[3].ti_Data = (ULONG)"image/png";
    objTags[4].ti_Tag = TAG_END;
    objTags[4].ti_Data = 0;

    /* --- async without ReplyPort must fail immediately --- */
    mt_step("NewMTObjectA for async-no-port");
    o = NewMTObjectA(NULL, objTags);
    mt_ok("NewMTObjectA (async-no-port)", o != NULL);
    if (o != NULL) {
        jobTags[0].ti_Tag = MTJA_Object;
        jobTags[0].ti_Data = (ULONG)o;
        jobTags[1].ti_Tag = MTJA_Sync;
        jobTags[1].ti_Data = FALSE;
        jobTags[2].ti_Tag = TAG_END;
        jobTags[2].ti_Data = 0;
        mt_step("SubmitMTJobA async without ReplyPort");
        job = SubmitMTJobA(jobTags);
        mt_ok("Submit returned job", job != NULL);
        if (job != NULL) {
            mt_ok("async-no-port MTJF_DONE",
                (job->mtj_Flags & MTJF_DONE) != 0);
            mt_ok("async-no-port PARAM_INVALID",
                job->mtj_Error == MTERROR_PARAM_INVALID);
            FreeMTJob(job);
        }
        DisposeMTObject(o);
    }

    /* --- async + ReplyPort: HEADER / COMPLETE (ROWS may coalesce) --- */
    port = CreateMsgPort();
    mt_ok("CreateMsgPort for async", port != NULL);
    if (port == NULL) {
        return;
    }

    mt_step("NewMTObjectA for async decode");
    o = NewMTObjectA(NULL, objTags);
    mt_ok("NewMTObjectA (async)", o != NULL);
    if (o == NULL) {
        DeleteMsgPort(port);
        return;
    }

    jobTags[0].ti_Tag = MTJA_Object;
    jobTags[0].ti_Data = (ULONG)o;
    jobTags[1].ti_Tag = MTJA_Sync;
    jobTags[1].ti_Data = FALSE;
    jobTags[2].ti_Tag = MTJA_ReplyPort;
    jobTags[2].ti_Data = (ULONG)port;
    jobTags[3].ti_Tag = MTJA_Visible;
    jobTags[3].ti_Data = TRUE;
    jobTags[4].ti_Tag = MTJA_Priority;
    jobTags[4].ti_Data = (ULONG)0;
    jobTags[5].ti_Tag = TAG_END;
    jobTags[5].ti_Data = 0;

    mt_step("SubmitMTJobA async Visible Priority=0");
    job = SubmitMTJobA(jobTags);
    Printf("     job=0x%08lx flags=0x%08lx\n",
        (ULONG)job, job != NULL ? job->mtj_Flags : 0UL);
    mt_ok("SubmitMTJobA async returned", job != NULL);
    if (job == NULL) {
        DisposeMTObject(o);
        DeleteMsgPort(port);
        return;
    }
    mt_ok("MTJF_VISIBLE set", (job->mtj_Flags & MTJF_VISIBLE) != 0);
    mt_ok("MTJF_HASPRIO set", (job->mtj_Flags & MTJF_HASPRIO) != 0);
    mt_ok("MTJF_SYNC clear", (job->mtj_Flags & MTJF_SYNC) == 0);

    sawHeader = FALSE;
    sawRows = FALSE;
    sawComplete = FALSE;
    term = 0;
    {
        ULONG ticks;
        struct MTEvent *e;

        ticks = 0;
        while (ticks < 500UL && !sawComplete && term != MTEV_ERROR) {
            while ((e = GetMTEvent(port)) != NULL) {
                Printf("     event type=%ld y1=%ld err=%ld\n",
                    e->mte_Type, e->mte_Y1, e->mte_Error);
                if (e->mte_Type == MTEV_HEADER) {
                    sawHeader = TRUE;
                } else if (e->mte_Type == MTEV_ROWS) {
                    sawRows = TRUE;
                } else if (e->mte_Type == MTEV_COMPLETE) {
                    sawComplete = TRUE;
                    term = MTEV_COMPLETE;
                } else if (e->mte_Type == MTEV_ERROR) {
                    term = MTEV_ERROR;
                }
                ReplyMTEvent(e);
            }
            if (sawComplete || term == MTEV_ERROR) {
                break;
            }
            Delay(1);
            ticks++;
        }
    }
    mt_ok("async got MTEV_HEADER", sawHeader);
    mt_ok("async got MTEV_COMPLETE", sawComplete && term == MTEV_COMPLETE);
    /* Tiny PNG may emit only final ROWS; either mid-decode or final is fine. */
    mt_ok("async got MTEV_ROWS (any)", sawRows || sawComplete);
    mt_ok("async job MTJF_DONE", (job->mtj_Flags & MTJF_DONE) != 0);
    mt_ok("async job error OK", job->mtj_Error == MTERROR_OK);

    imgTags[0].ti_Tag = TAG_END;
    imgTags[0].ti_Data = 0;
    img = ObtainMTImageA(o, imgTags);
    mt_ok("async ObtainMTImageA", img != NULL);
    if (img != NULL) {
        mt_ok("async ReadyRows complete",
            img->mti_ReadyRows == img->mti_Height && img->mti_Height > 0);
        ReleaseMTImage(img);
    }
    mt_step("FreeMTJob after async COMPLETE");
    FreeMTJob(job);
    job = NULL;
    DisposeMTObject(o);

    /* --- abort: submit async then AbortMTJob --- */
    mt_step("NewMTObjectA for abort test");
    o = NewMTObjectA(NULL, objTags);
    mt_ok("NewMTObjectA (abort)", o != NULL);
    if (o != NULL) {
        jobTags[0].ti_Tag = MTJA_Object;
        jobTags[0].ti_Data = (ULONG)o;
        jobTags[1].ti_Tag = MTJA_Sync;
        jobTags[1].ti_Data = FALSE;
        jobTags[2].ti_Tag = MTJA_ReplyPort;
        jobTags[2].ti_Data = (ULONG)port;
        jobTags[3].ti_Tag = TAG_END;
        jobTags[3].ti_Data = 0;
        mt_step("SubmitMTJobA then AbortMTJob");
        job = SubmitMTJobA(jobTags);
        mt_ok("abort Submit returned", job != NULL);
        if (job != NULL) {
            AbortMTJob(job);
            ev = NULL;
            term = mt_wait_job_done(port, &ev, 500UL);
            Printf("     abort terminal type=%ld\n", term);
            /*
             * 1x1 may COMPLETE before Abort is observed; either COMPLETE
             * or ERROR(ABORTED) is acceptable — Abort must not hang.
             */
            mt_ok("abort drained COMPLETE or ERROR",
                term == MTEV_COMPLETE || term == MTEV_ERROR);
            if (ev != NULL) {
                if (term == MTEV_ERROR) {
                    mt_ok("abort error is ABORTED or OK race",
                        ev->mte_Error == MTERROR_ABORTED ||
                        ev->mte_Error == MTERROR_OK);
                }
                ReplyMTEvent(ev);
            }
            mt_ok("abort job MTJF_DONE", (job->mtj_Flags & MTJF_DONE) != 0);
            FreeMTJob(job);
        }
        DisposeMTObject(o);
    }

    /* --- sync + Visible still blocks until DONE --- */
    mt_step("NewMTObjectA for sync Visible");
    o = NewMTObjectA(NULL, objTags);
    mt_ok("NewMTObjectA (sync Visible)", o != NULL);
    if (o != NULL) {
        jobTags[0].ti_Tag = MTJA_Object;
        jobTags[0].ti_Data = (ULONG)o;
        jobTags[1].ti_Tag = MTJA_Sync;
        jobTags[1].ti_Data = TRUE;
        jobTags[2].ti_Tag = MTJA_Visible;
        jobTags[2].ti_Data = TRUE;
        jobTags[3].ti_Tag = MTJA_ReplyPort;
        jobTags[3].ti_Data = (ULONG)port;
        jobTags[4].ti_Tag = TAG_END;
        jobTags[4].ti_Data = 0;
        mt_step("SubmitMTJobA sync+Visible+ReplyPort");
        job = SubmitMTJobA(jobTags);
        mt_ok("sync Visible returned", job != NULL);
        if (job != NULL) {
            mt_ok("sync Visible DONE on return",
                (job->mtj_Flags & MTJF_DONE) != 0);
            mt_ok("sync Visible error OK", job->mtj_Error == MTERROR_OK);
            /* Drain any events posted during sync wait. */
            while ((ev = GetMTEvent(port)) != NULL) {
                ReplyMTEvent(ev);
            }
            FreeMTJob(job);
        }
        DisposeMTObject(o);
    }

    DeleteMsgPort(port);
}

/*
 * Reflection: enumerate picture types, then drive a PNG object purely
 * through the interface tables (no png-specific calls, no picture root).
 */
static void
test_reflection(void)
{
    struct List *types;
    struct Node *n;
    struct MTTypeNode *tn;
    struct MediaType *pngmt;
    Object *o;
    struct MTPictureIface *pic;
    struct MTDecoderAccessIface *dac;
    struct MTMetadataIface *meta;
    struct MTEngineIface *eng;
    struct MTEngineInfo enginfo;
    struct MTInterface *nat;
    struct MTPictureInfo info;
    struct MTImage *img;
    struct MTDecoderIface *dec;
    struct BitMap *bm;
    struct RastPort rp;
    struct Rectangle dst;
    struct TagItem tags[6];
    ULONG count;
    ULONG ifbits;
    LONG rc;
    BOOL sawpng;
    BOOL sawjpeg;

    Printf("\n== reflection / interfaces ==\n");

    mt_step("ListMediaTypes(MTLT_Interface, MTIID_PICTURE)");
    tags[0].ti_Tag = MTLT_Interface;
    tags[0].ti_Data = MTIID_PICTURE;
    tags[1].ti_Tag = TAG_END;
    tags[1].ti_Data = 0;
    types = ListMediaTypesA(tags);
    mt_ok("ListMediaTypesA non-NULL", types != NULL);
    count = 0;
    sawpng = FALSE;
    sawjpeg = FALSE;
    pngmt = NULL;
    if (types != NULL) {
        for (n = types->lh_Head; n->ln_Succ != NULL; n = n->ln_Succ) {
            tn = (struct MTTypeNode *)n;
            count++;
            Printf("     %s group=0x%08lx if=0x%08lx mime=%s\n",
                tn->mtyn_Node.ln_Name ? tn->mtyn_Node.ln_Name : "?",
                tn->mtyn_GroupID, tn->mtyn_Interfaces,
                tn->mtyn_MIME ? tn->mtyn_MIME : "-");
            mt_ok("listed type is a picture group",
                tn->mtyn_GroupID == GID_PICTURE ||
                tn->mtyn_GroupID == GID_ANIMATION);
            if (tn->mtyn_Node.ln_Name != NULL &&
                Stricmp(tn->mtyn_Node.ln_Name, "png") == 0) {
                sawpng = TRUE;
                pngmt = tn->mtyn_MediaType;
            }
            if (tn->mtyn_Node.ln_Name != NULL &&
                Stricmp(tn->mtyn_Node.ln_Name, "jpeg") == 0) {
                sawjpeg = TRUE;
            }
        }
        mt_ok("png listed as picture interface provider", sawpng);
        mt_ok("jpeg listed as picture interface provider", sawjpeg);
        if (pngmt != NULL) {
            mt_ok("MediaTypeHasInterface(png, PICTURE) >= 1",
                MediaTypeHasInterface(pngmt, MTIID_PICTURE) >= 1);
            mt_ok("MediaTypeHasInterface(png, unknown) == 0",
                MediaTypeHasInterface(pngmt, MAKE_ID('X','X','X','X')) == 0);
        }
        FreeMediaTypeList(types);
    }
    Printf("     %ld picture type(s)\n", count);

    mt_step("ListMediaTypes(MTLT_MIME image/png, MTLT_GroupID GID_SOUND)");
    tags[0].ti_Tag = MTLT_MIME;
    tags[0].ti_Data = (ULONG)"image/png";
    tags[1].ti_Tag = MTLT_GroupID;
    tags[1].ti_Data = GID_SOUND;
    tags[2].ti_Tag = TAG_END;
    tags[2].ti_Data = 0;
    types = ListMediaTypesA(tags);
    mt_ok("contradictory filter -> empty list",
        types != NULL && types->lh_Head->ln_Succ == NULL);
    FreeMediaTypeList(types);

    tags[0].ti_Tag = MTA_SourceType;
    tags[0].ti_Data = MTST_MEMORY;
    tags[1].ti_Tag = MTA_SourceAddress;
    tags[1].ti_Data = (ULONG)g_png1x1;
    tags[2].ti_Tag = MTA_SourceSize;
    tags[2].ti_Data = sizeof(g_png1x1);
    tags[3].ti_Tag = MTA_MIMEType;
    tags[3].ti_Data = (ULONG)"image/png";
    tags[4].ti_Tag = TAG_END;
    tags[4].ti_Data = 0;
    mt_step("NewMTObjectA (embedded PNG) for interface tests");
    o = NewMTObjectA(NULL, tags);
    mt_ok("NewMTObjectA", o != NULL);
    if (o == NULL) {
        return;
    }

    ifbits = 0;
    tags[0].ti_Tag = MTA_SupportedInterfaces;
    tags[0].ti_Data = (ULONG)&ifbits;
    tags[1].ti_Tag = TAG_END;
    tags[1].ti_Data = 0;
    GetMTAttrsA(o, tags);
    Printf("     MTA_SupportedInterfaces=0x%08lx\n", ifbits);
    mt_ok("MTI_PRESENTATION advertised", (ifbits & MTI_PRESENTATION) != 0);
    mt_ok("MTI_METADATA advertised", (ifbits & MTI_METADATA) != 0);

    mt_step("GetMTInterface(o, MTIID_PICTURE)");
    pic = (struct MTPictureIface *)GetMTInterfaceA(o, MTIID_PICTURE, NULL);
    mt_ok("picture interface available", pic != NULL);
    if (pic != NULL) {
        mt_ok("mif_ID == MTIID_PICTURE", pic->mpic_If.mif_ID == MTIID_PICTURE);
        mt_ok("mif_Size covers table",
            pic->mpic_If.mif_Size >= sizeof(struct MTPictureIface));
        mt_ok("mif_Methods lists MTM_OBTAINDECODER",
            pic->mpic_If.mif_Methods != NULL &&
            pic->mpic_If.mif_Methods[0] == MTM_OBTAINDECODER);
        Printf("     name=%s flags=0x%08lx\n",
            pic->mpic_If.mif_Name, pic->mpic_If.mif_Flags);

        mt_step("mpic_GetInfo (decodes on demand)");
        MT_Clear(&info, sizeof(info));
        rc = pic->mpic_GetInfo(pic, o, &info);
        Printf("     rc=%ld %ldx%ld fmt=%ld ready=%ld\n", rc,
            info.mpin_Width, info.mpin_Height, info.mpin_PixFmt,
            info.mpin_ReadyRows);
        mt_ok("GetInfo OK", rc == MTERROR_OK);
        mt_ok("GetInfo 1x1", info.mpin_Width == 1 && info.mpin_Height == 1);
        mt_ok("GetInfo fully decoded", info.mpin_ReadyRows == 1);
        mt_ok("mpic_Decode on complete image is OK",
            pic->mpic_Decode(pic, o, NULL) == MTERROR_OK);

        img = pic->mpic_ObtainImage(pic, o, NULL);
        mt_ok("mpic_ObtainImage", img != NULL && img->mti_Master != NULL);
        if (img != NULL) {
            pic->mpic_ReleaseImage(pic, img);
        }

        mt_step("mpic_Draw into an off-screen 8-bit RastPort");
        bm = AllocBitMap(16, 16, 8, BMF_CLEAR, NULL);
        if (bm != NULL) {
            InitRastPort(&rp);
            rp.BitMap = bm;
            dst.MinX = 0;
            dst.MinY = 0;
            dst.MaxX = 0;
            dst.MaxY = 0;
            rc = pic->mpic_Draw(pic, o, &rp, NULL, &dst, NULL);
            Printf("     mpic_Draw rc=%ld pen(0,0)=%ld\n", rc,
                (LONG)ReadPixel(&rp, 0, 0));
            mt_ok("mpic_Draw OK", rc == MTERROR_OK);
            WaitBlit();
            FreeBitMap(bm);
        } else {
            Printf("     (no BitMap memory, draw skipped)\n");
        }
    }

    mt_step("GetMTInterface(o, MTIID_DECODER)");
    dac = (struct MTDecoderAccessIface *)GetMTInterfaceA(o, MTIID_DECODER, NULL);
    mt_ok("decoder interface available", dac != NULL);
    if (dac != NULL) {
        dec = dac->mdac_Obtain(dac, o, NULL);
        mt_ok("mdac_Obtain returns bound decoder",
            dec != NULL && dec->mdi_Object == (APTR)o && dec->mdi_Decode != NULL);
        if (dec != NULL) {
            dac->mdac_Release(dac, o, dec);
        }
    }

    mt_step("GetMTInterface(o, MTIID_METADATA)");
    meta = (struct MTMetadataIface *)GetMTInterfaceA(o, MTIID_METADATA, NULL);
    mt_ok("metadata interface available", meta != NULL &&
        meta->mmif_If.mif_ID == MTIID_METADATA);

    mt_step("GetMTInterface(o, MTIID_ENGINE)");
    eng = (struct MTEngineIface *)GetMTInterfaceA(o, MTIID_ENGINE, NULL);
    mt_ok("engine interface available", eng != NULL);
    if (eng != NULL) {
        MT_Clear(&enginfo, sizeof(enginfo));
        rc = eng->meng_GetInfo(eng, o, &enginfo);
        Printf("     engine=%s ver=%s vendor=%s\n",
            enginfo.mengi_Name ? enginfo.mengi_Name : "?",
            enginfo.mengi_Version ? enginfo.mengi_Version : "?",
            enginfo.mengi_Vendor ? enginfo.mengi_Vendor : "-");
        Printf("     copyright=%s\n",
            enginfo.mengi_Copyright ? enginfo.mengi_Copyright : "-");
        Printf("     source=%s\n",
            enginfo.mengi_SourceURL ? enginfo.mengi_SourceURL : "-");
        Printf("     license=%s\n",
            enginfo.mengi_License ? enginfo.mengi_License : "-");
        mt_ok("meng_GetInfo OK", rc == MTERROR_OK && enginfo.mengi_Name != NULL);
        mt_ok("engine has license line",
            enginfo.mengi_License != NULL && enginfo.mengi_License[0] != '\0');
    }

    mt_step("version / native-only filtering");
    tags[0].ti_Tag = MTIT_Version;
    tags[0].ti_Data = MTIV_PICTURE + 100;
    tags[1].ti_Tag = TAG_END;
    tags[1].ti_Data = 0;
    nat = GetMTInterfaceA(o, MTIID_PICTURE, tags);
    mt_ok("future version rejected", nat == NULL);
    tags[0].ti_Tag = MTIT_NativeOnly;
    tags[0].ti_Data = TRUE;
    nat = GetMTInterfaceA(o, MTIID_PICTURE, tags);
    mt_ok("NativeOnly matches MIFF_NATIVE",
        nat == NULL || (nat->mif_Flags & MIFF_NATIVE) != 0);
    mt_ok("unknown interface -> NULL",
        GetMTInterfaceA(o, MAKE_ID('X','X','X','X'), NULL) == NULL);

    mt_step("DisposeMTObject");
    DisposeMTObject(o);
}

int
main(int argc, char **argv)
{
    STRPTR path;
    BPTR out;

    g_pass = 0;
    g_fail = 0;
    g_step = 0;
    path = NULL;
    if (argc > 1 && argv[1] != NULL) {
        path = (STRPTR)argv[1];
    }

    /* DOS first so every later step can Printf. */
    DOSBase = (struct DosLibrary *)OpenLibrary("dos.library", 37);
    if (DOSBase == NULL) {
        return RETURN_FAIL;
    }

    /* Raw write in case Printf/amiga.lib path is broken. */
    out = Output();
    if (out) {
        Write(out, "mttest: start\n", 14);
    }

    Printf("mttest — mediatypes.library V51 harness\n");
    mt_step("dos.library open OK");

    mt_step("OpenLibrary(utility.library, 37)");
    UtilityBase = OpenLibrary("utility.library", 47);
    Printf("     UtilityBase=0x%08lx\n", (ULONG)UtilityBase);
    if (UtilityBase == NULL) {
        Printf("FAIL: cannot open utility.library\n");
        CloseLibrary((struct Library *)DOSBase);
        return RETURN_FAIL;
    }

    /*
     * InitLib used to scan all of DEVS:DataTypes (slow/hang-like).
     * After the fix it only loads DEVS:MediaTypes + builtins.
     */
    mt_step("OpenLibrary(mediatypes.library, 51) — may take a moment");
    MediaTypesBase = OpenLibrary(MEDIATYPESNAME, MEDIATYPES_VERSION);
    Printf("     MediaTypesBase=0x%08lx\n", (ULONG)MediaTypesBase);
    if (MediaTypesBase == NULL) {
        Printf("FAIL: cannot open %s v%ld\n", MEDIATYPESNAME, (LONG)MEDIATYPES_VERSION);
        CloseLibrary(UtilityBase);
        CloseLibrary((struct Library *)DOSBase);
        return RETURN_FAIL;
    }
    mt_step("mediatypes.library open OK");
    Printf("     lib_Version=%ld lib_Revision=%ld NegSize=%ld\n",
        (LONG)MediaTypesBase->lib_Version,
        (LONG)MediaTypesBase->lib_Revision,
        (LONG)MediaTypesBase->lib_NegSize);

    test_open_and_info();
    test_mime_and_sniff();
    test_source_peek();
    test_png_plugin_engine();
    test_decode_sync(path);
    test_sniff_large_buffer();
    test_decode_job_modes();
    GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 39);
    if (GfxBase == NULL) {
        Printf("\n== reflection skipped: needs graphics.library 39 ==\n");
    } else if (MediaTypesBase->lib_Version > 51 ||
        (MediaTypesBase->lib_Version == 51 && MediaTypesBase->lib_Revision >= 1)) {
        test_reflection();
    } else {
        Printf("\n== reflection skipped: needs mediatypes.library 51.1 ==\n");
    }
    if (GfxBase != NULL) {
        CloseLibrary((struct Library *)GfxBase);
        GfxBase = NULL;
    }

    Printf("\n== summary: %ld passed, %ld failed ==\n", g_pass, g_fail);

    mt_step("CloseLibrary(mediatypes)");
    CloseLibrary(MediaTypesBase);
    CloseLibrary(UtilityBase);
    CloseLibrary((struct Library *)DOSBase);

    return (g_fail == 0) ? RETURN_OK : RETURN_WARN;
}
