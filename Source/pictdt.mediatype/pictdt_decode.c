/*
 * pictdt_decode.c - picture.datatype → MTImage bridge for pictdt.mediatype.
 *
 * Spools the entire MTSource into RAM (datatypes need a full blob), opens
 * a GID_PICTURE object, then copies pixels with PDTM_READPIXELARRAY into
 * WriteMTImageRowsA.
 *
 * Use NewDTObjectA / GetDTAttrsA with heap TagItem arrays (same PARMS=REG
 * as the rest of the module — mixed STACK/REG renames symbols with @ and
 * breaks the link to PictdtCreateDecoder / PictdtFreeDecoder).
 *
 * NewDTObject fallbacks mirror AWeb imgsource: memory → memory+remap on
 * the default public screen → spill to T: + DTST_FILE.
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <exec/tasks.h>
#include <proto/exec.h>
#include <proto/utility.h>
#include <proto/dos.h>
#include <proto/datatypes.h>
#include <proto/intuition.h>
#include <proto/alib.h>
#include <datatypes/datatypes.h>
#include <datatypes/datatypesclass.h>
#include <datatypes/pictureclass.h>
#include <intuition/classusr.h>
#include <intuition/screens.h>

#include <libraries/mediatypes.h>
#include <libraries/mtdecoder.h>
#include <libraries/mtimage.h>
#include <libraries/mtsource.h>
#include <proto/mediatypes.h>
#include <mediatypes/compiler.h>

#include <mediatypes/mt_amiga.h>
#include "pictdt_class.h"

#define PICTDT_MAX_SPOOL    (16UL * 1024UL * 1024UL)
#define PICTDT_MAX_DIM      8192UL
#define PICTDT_CHUNK_ROWS   8UL

struct PictdtSession
{
    struct MTDecoderIface  iface;
    struct MTSource       *source;
    struct MTImage        *image;
    Object                *dto;
    UBYTE                 *spool;
    ULONG                  spool_len;
    ULONG                  spool_cap;
    UBYTE                 *tempPath;  /* T: spill; deleted on close */
    ULONG                  width;
    ULONG                  height;
    ULONG                  bpp;       /* bytes per pixel in pixfmt */
    ULONG                  pixfmt;    /* PBPAFMT_* */
    ULONG                  rowmod;    /* PDTM_READPIXELARRAY bytes/row */
    LONG                   aborted;
    LONG                   header_done;
    LONG                   decoded;
};

extern struct ExecBase *SysBase;

static LONG __STDARGS__ __SAVE_DS__ pictdt_header(APTR session);
static LONG __STDARGS__ __SAVE_DS__ pictdt_decode(APTR session,
    struct MTDecodeRequest *req);
static VOID __STDARGS__ __SAVE_DS__ pictdt_abort(APTR session);
static VOID __STDARGS__ __SAVE_DS__ pictdt_close(APTR session);

static LONG pictdt_header_i(struct PictdtSession *s);
static LONG pictdt_decode_i(struct PictdtSession *s);
static void pictdt_close_i(struct PictdtSession *s);
static LONG pictdt_spool_all(struct PictdtSession *s);
static LONG pictdt_ensure_spool(struct PictdtSession *s, ULONG need);
static Object *pictdt_open_dto(struct PictdtSession *s);
static LONG pictdt_layout(Object *dto);
static LONG pictdt_read_size(Object *dto, ULONG *wOut, ULONG *hOut);
static LONG pictdt_probe_format(struct PictdtSession *s);

/*
 * Worker procs often have Output() == NIL:.  Always append to T:pictdt.log
 * so MediaView runs leave a breadcrumb; also echo to the shell when present.
 */
static void
pictdt_dbg(CONST_STRPTR msg)
{
    BPTR out;
    BPTR log;
    LONG len;

    if (msg == NULL) {
        return;
    }
    len = (LONG)MT_StrLen(msg);
    out = Output();
    if (out != 0) {
        Write(out, (APTR)msg, len);
    }
    log = Open("T:pictdt.log", MODE_READWRITE);
    if (log != 0) {
        Seek(log, 0, OFFSET_END);
        Write(log, (APTR)msg, len);
        Close(log);
    }
}

static LONG
pictdt_ensure_spool(struct PictdtSession *s, ULONG need)
{
    UBYTE *nbuf;
    ULONG ncap;

    if (s == NULL) {
        return FALSE;
    }
    if (need <= s->spool_cap) {
        return TRUE;
    }
    if (need > PICTDT_MAX_SPOOL) {
        return FALSE;
    }
    ncap = s->spool_cap != 0 ? s->spool_cap : 4096UL;
    while (ncap < need) {
        if (ncap > PICTDT_MAX_SPOOL / 2UL) {
            ncap = PICTDT_MAX_SPOOL;
            break;
        }
        ncap *= 2UL;
    }
    if (ncap < need) {
        return FALSE;
    }
    nbuf = (UBYTE *)AllocVec(ncap, MEMF_PUBLIC);
    if (nbuf == NULL) {
        return FALSE;
    }
    if (s->spool != NULL && s->spool_len > 0) {
        CopyMem(s->spool, nbuf, s->spool_len);
    }
    if (s->spool != NULL) {
        FreeVec(s->spool);
    }
    s->spool = nbuf;
    s->spool_cap = ncap;
    return TRUE;
}

static LONG
pictdt_spool_all(struct PictdtSession *s)
{
    ULONG avail;
    APTR win;
    LONG wrc;
    ULONG got;

    if (s == NULL || s->source == NULL) {
        return MTERROR_PARAM_INVALID;
    }

    for (;;) {
        if (s->aborted) {
            return MTERROR_ABORTED;
        }
        avail = 0;
        win = PeekMTSource(s->source, &avail);
        if (win != NULL && avail > 0) {
            got = avail;
            if (s->spool_len + got > PICTDT_MAX_SPOOL) {
                return MTERROR_NO_MEMORY;
            }
            if (!pictdt_ensure_spool(s, s->spool_len + got)) {
                return MTERROR_NO_MEMORY;
            }
            CopyMem(win, s->spool + s->spool_len, got);
            ConsumeMTSource(s->source, got);
            s->spool_len += got;
            continue;
        }
        wrc = WaitMTSource(s->source, 1, MTWAIT_CAN_BLOCK);
        if (wrc <= 0) {
            break;
        }
    }

    if (s->spool_len == 0) {
        return MTERROR_NOT_ENOUGH_DATA;
    }
    return MTERROR_OK;
}

static void
pictdt_dispose_dto(struct PictdtSession *s)
{
    if (s == NULL || s->dto == NULL) {
        return;
    }
    if (DataTypesBase != NULL) {
        DisposeDTObject(s->dto);
    }
    s->dto = NULL;
}

static LONG
pictdt_layout(Object *dto)
{
    struct gpLayout *gpl;
    LONG ok;

    if (dto == NULL) {
        return FALSE;
    }
    gpl = (struct gpLayout *)AllocVec(sizeof(struct gpLayout),
        MEMF_PUBLIC | MEMF_CLEAR);
    if (gpl == NULL) {
        return FALSE;
    }
    gpl->MethodID = DTM_PROCLAYOUT;
    gpl->gpl_GInfo = NULL;
    gpl->gpl_Initial = TRUE;
    ok = (LONG)DoMethodA(dto, (Msg)gpl);
    FreeVec(gpl);
    return ok ? TRUE : FALSE;
}

static LONG
pictdt_read_size(Object *dto, ULONG *wOut, ULONG *hOut)
{
    ULONG w, h;
    struct BitMapHeader *bmh;
    struct TagItem *tags;

    w = 0;
    h = 0;
    bmh = NULL;
    tags = (struct TagItem *)AllocVec(4 * sizeof(struct TagItem),
        MEMF_PUBLIC | MEMF_CLEAR);
    if (tags == NULL) {
        return FALSE;
    }
    tags[0].ti_Tag = DTA_NominalHoriz;
    tags[0].ti_Data = (ULONG)&w;
    tags[1].ti_Tag = DTA_NominalVert;
    tags[1].ti_Data = (ULONG)&h;
    tags[2].ti_Tag = PDTA_BitMapHeader;
    tags[2].ti_Data = (ULONG)&bmh;
    tags[3].ti_Tag = TAG_END;
    GetDTAttrsA(dto, tags);
    FreeVec(tags);
    if ((w == 0 || h == 0) && bmh != NULL) {
        w = bmh->bmh_Width;
        h = bmh->bmh_Height;
    }
    if (w == 0 || h == 0 || w > PICTDT_MAX_DIM || h > PICTDT_MAX_DIM) {
        return FALSE;
    }
    *wOut = w;
    *hOut = h;
    return TRUE;
}

/*
 * Open picture.datatype for READPIXELARRAY export.
 *
 * Always keep the source bitmap (PDTA_FreeSourceBitMap=FALSE) and prefer
 * Remap=FALSE: remapped DestBitMap is pen indices — if the source is freed,
 * PDTM_READPIXELARRAY synthesises from pens and the Fast buffer looks
 * scrambled. AWeb can FreeSourceBitMap because it blits DestBitMap; we cannot.
 */
static Object *
pictdt_new_mem(APTR data, ULONG len, struct Screen *scr, LONG remap)
{
    struct TagItem *tags;
    Object *dto;
    ULONG n;

    tags = (struct TagItem *)AllocVec(14 * sizeof(struct TagItem),
        MEMF_PUBLIC | MEMF_CLEAR);
    if (tags == NULL) {
        return NULL;
    }
    n = 0;
    tags[n].ti_Tag = DTA_SourceType;
    tags[n++].ti_Data = DTST_MEMORY;
    tags[n].ti_Tag = DTA_SourceAddress;
    tags[n++].ti_Data = (ULONG)data;
    tags[n].ti_Tag = DTA_SourceSize;
    tags[n++].ti_Data = len;
    tags[n].ti_Tag = DTA_GroupID;
    tags[n++].ti_Data = GID_PICTURE;
    tags[n].ti_Tag = DTA_Name;
    tags[n++].ti_Data = (ULONG)"picture.iff";
    tags[n].ti_Tag = PDTA_Remap;
    tags[n++].ti_Data = remap ? TRUE : FALSE;
    tags[n].ti_Tag = PDTA_SourceMode;
    tags[n++].ti_Data = PMODE_V43;
    tags[n].ti_Tag = PDTA_DestMode;
    tags[n++].ti_Data = PMODE_V43;
    tags[n].ti_Tag = PDTA_UseFriendBitMap;
    tags[n++].ti_Data = FALSE;
    tags[n].ti_Tag = PDTA_FreeSourceBitMap;
    tags[n++].ti_Data = FALSE;
    if (remap && scr != NULL) {
        tags[n].ti_Tag = PDTA_Screen;
        tags[n++].ti_Data = (ULONG)scr;
        tags[n].ti_Tag = OBP_Precision;
        tags[n++].ti_Data = PRECISION_IMAGE;
    }
    tags[n].ti_Tag = TAG_END;
    dto = NewDTObjectA(NULL, tags);
    FreeVec(tags);
    return dto;
}

static Object *
pictdt_new_file(STRPTR path, struct Screen *scr, LONG remap)
{
    struct TagItem *tags;
    Object *dto;
    ULONG n;

    tags = (struct TagItem *)AllocVec(12 * sizeof(struct TagItem),
        MEMF_PUBLIC | MEMF_CLEAR);
    if (tags == NULL) {
        return NULL;
    }
    n = 0;
    tags[n].ti_Tag = DTA_SourceType;
    tags[n++].ti_Data = DTST_FILE;
    tags[n].ti_Tag = DTA_GroupID;
    tags[n++].ti_Data = GID_PICTURE;
    tags[n].ti_Tag = PDTA_Remap;
    tags[n++].ti_Data = remap ? TRUE : FALSE;
    tags[n].ti_Tag = PDTA_SourceMode;
    tags[n++].ti_Data = PMODE_V43;
    tags[n].ti_Tag = PDTA_DestMode;
    tags[n++].ti_Data = PMODE_V43;
    tags[n].ti_Tag = PDTA_UseFriendBitMap;
    tags[n++].ti_Data = FALSE;
    tags[n].ti_Tag = PDTA_FreeSourceBitMap;
    tags[n++].ti_Data = FALSE;
    if (remap && scr != NULL) {
        tags[n].ti_Tag = PDTA_Screen;
        tags[n++].ti_Data = (ULONG)scr;
        tags[n].ti_Tag = OBP_Precision;
        tags[n++].ti_Data = PRECISION_IMAGE;
    }
    tags[n].ti_Tag = TAG_END;
    dto = NewDTObjectA(path, tags);
    FreeVec(tags);
    return dto;
}

static Object *
pictdt_open_dto(struct PictdtSession *s)
{
    Object *dto;
    struct Screen *scr;
    BPTR fh;
    LONG wrote;
    UBYTE *path;

    if (s == NULL || s->spool == NULL || s->spool_len == 0 ||
        DataTypesBase == NULL) {
        return NULL;
    }

    /* 1) DTST_MEMORY, no remap */
    dto = pictdt_new_mem(s->spool, s->spool_len, NULL, FALSE);
    if (dto != NULL) {
        pictdt_dbg("pictdt: NewDTObject memory/noremap ok\n");
        return dto;
    }
    {
        UBYTE line[48];
        APTR fmtArgs[1];

        fmtArgs[0] = (APTR)IoErr();
        VSNPrintf((STRPTR)line, sizeof(line),
            (CONST_STRPTR)"pictdt: memory/noremap fail IoErr=%ld\n", fmtArgs);
        pictdt_dbg(line);
    }

    /* 2) DTST_MEMORY + remap onto the default public screen */
    scr = LockPubScreen(NULL);
    if (scr != NULL) {
        dto = pictdt_new_mem(s->spool, s->spool_len, scr, TRUE);
        UnlockPubScreen(NULL, scr);
        if (dto != NULL) {
            pictdt_dbg("pictdt: NewDTObject memory/remap ok\n");
            return dto;
        }
        {
            UBYTE line[48];
            APTR fmtArgs[1];

            fmtArgs[0] = (APTR)IoErr();
            VSNPrintf((STRPTR)line, sizeof(line),
                (CONST_STRPTR)"pictdt: memory/remap fail IoErr=%ld\n", fmtArgs);
            pictdt_dbg(line);
        }
    } else {
        pictdt_dbg("pictdt: LockPubScreen failed\n");
    }

    /* 3) Spill to T: and open as DTST_FILE */
    path = (UBYTE *)AllocVec(48, MEMF_PUBLIC | MEMF_CLEAR);
    if (path == NULL) {
        return NULL;
    }
    {
        APTR fmtArgs[1];

        fmtArgs[0] = (APTR)(ULONG)FindTask(NULL);
        VSNPrintf((STRPTR)path, 48,
            (CONST_STRPTR)"T:MTPictdt.%08lx", fmtArgs);
    }
    fh = Open(path, MODE_NEWFILE);
    if (fh == 0) {
        pictdt_dbg("pictdt: T: spill Open failed\n");
        FreeVec(path);
        return NULL;
    }
    wrote = Write(fh, s->spool, (LONG)s->spool_len);
    Close(fh);
    if (wrote != (LONG)s->spool_len) {
        pictdt_dbg("pictdt: T: spill Write short\n");
        DeleteFile(path);
        FreeVec(path);
        return NULL;
    }

    /* Prefer file/noremap; remap only if that fails. */
    dto = pictdt_new_file(path, NULL, FALSE);
    if (dto == NULL) {
        scr = LockPubScreen(NULL);
        if (scr != NULL) {
            dto = pictdt_new_file(path, scr, TRUE);
            UnlockPubScreen(NULL, scr);
        }
    }
    if (dto != NULL) {
        pictdt_dbg("pictdt: NewDTObject file ok\n");
        s->tempPath = path;
        return dto;
    }
    {
        UBYTE line[48];

        APTR fmtArgs[1];

        fmtArgs[0] = (APTR)IoErr();
        VSNPrintf((STRPTR)line, sizeof(line),
            (CONST_STRPTR)"pictdt: file NewDTObject fail IoErr=%ld\n", fmtArgs);
        pictdt_dbg(line);
    }
    DeleteFile(path);
    FreeVec(path);
    return NULL;
}

/*
 * Probe PDTM_READPIXELARRAY. Prefer 4-byte ARGB/RGBA — several picture.datatype
 * builds pad or mis-stride 3-byte RGB rows (skewed/corrupt Fast buffer).
 */
static LONG
pictdt_probe_format(struct PictdtSession *s)
{
    struct pdtBlitPixelArray *pbpa;
    UBYTE *row;
    ULONG mod4;
    ULONG mod3;
    LONG ok;
    ULONG fmt;
    ULONG mtfmt;
    ULONG bpp;

    if (s == NULL || s->dto == NULL || s->width == 0) {
        return FALSE;
    }
    mod4 = s->width * 4UL;
    /* DWORD-align RGB rows; some subclasses require it. */
    mod3 = (s->width * 3UL + 3UL) & ~3UL;
    row = (UBYTE *)AllocVec(mod4 > mod3 ? mod4 : mod3,
        MEMF_PUBLIC | MEMF_CLEAR);
    pbpa = (struct pdtBlitPixelArray *)AllocVec(
        sizeof(struct pdtBlitPixelArray), MEMF_PUBLIC | MEMF_CLEAR);
    if (row == NULL || pbpa == NULL) {
        if (row != NULL) {
            FreeVec(row);
        }
        if (pbpa != NULL) {
            FreeVec(pbpa);
        }
        return FALSE;
    }

    pbpa->MethodID = PDTM_READPIXELARRAY;
    pbpa->pbpa_PixelData = row;
    pbpa->pbpa_Left = 0;
    pbpa->pbpa_Top = 0;
    pbpa->pbpa_Width = s->width;
    pbpa->pbpa_Height = 1;

    pbpa->pbpa_PixelFormat = PBPAFMT_ARGB;
    pbpa->pbpa_PixelArrayMod = mod4;
    ok = (LONG)DoMethodA(s->dto, (Msg)pbpa);
    if (ok) {
        fmt = PBPAFMT_ARGB;
        mtfmt = MTPF_ARGB32;
        bpp = 4;
        pictdt_dbg("pictdt: probe PBPAFMT_ARGB ok\n");
    } else {
        pbpa->pbpa_PixelFormat = PBPAFMT_RGBA;
        ok = (LONG)DoMethodA(s->dto, (Msg)pbpa);
        if (ok) {
            fmt = PBPAFMT_RGBA;
            mtfmt = MTPF_RGBA32;
            bpp = 4;
            pictdt_dbg("pictdt: probe PBPAFMT_RGBA ok\n");
        } else {
            pbpa->pbpa_PixelFormat = PBPAFMT_RGB;
            pbpa->pbpa_PixelArrayMod = mod3;
            ok = (LONG)DoMethodA(s->dto, (Msg)pbpa);
            if (ok) {
                fmt = PBPAFMT_RGB;
                mtfmt = MTPF_RGB24;
                bpp = 3;
                pictdt_dbg("pictdt: probe PBPAFMT_RGB ok\n");
            } else {
                FreeVec(row);
                FreeVec(pbpa);
                pictdt_dbg("pictdt: probe all formats failed\n");
                return FALSE;
            }
        }
    }

    FreeVec(row);
    FreeVec(pbpa);
    s->pixfmt = fmt;
    s->bpp = bpp;
    /* Store the stride we will pass to READPIXELARRAY (may exceed width*bpp). */
    s->rowmod = (bpp == 3) ? mod3 : mod4;
    if (bpp == 4) {
        s->image->mti_Flags |= MTIF_HAS_ALPHA;
    }
    if (SetMTImageGeometryA(s->image, s->width, s->height, mtfmt)
        != MTERROR_OK) {
        return FALSE;
    }
    return TRUE;
}

static LONG
pictdt_header_i(struct PictdtSession *s)
{
    LONG rc;
    ULONG w, h;

    if (s == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    /* Job may have filled iface pointers after CreateDecoder. */
    if (s->iface.mdi_Source != NULL) {
        s->source = s->iface.mdi_Source;
    }
    if (s->iface.mdi_Image != NULL) {
        s->image = s->iface.mdi_Image;
    }
    if (s->source == NULL || s->image == NULL) {
        pictdt_dbg("pictdt: header missing source/image\n");
        return MTERROR_PARAM_INVALID;
    }
    if (s->header_done) {
        return MTERROR_OK;
    }
    if (DataTypesBase == NULL) {
        return MTERROR_NOT_AVAILABLE;
    }

    rc = pictdt_spool_all(s);
    if (rc != MTERROR_OK) {
        pictdt_dbg("pictdt: spool failed\n");
        return rc;
    }
    {
        UBYTE line[80];

        APTR fmtArgs[5];

        fmtArgs[0] = (APTR)s->spool_len;
        fmtArgs[1] = (APTR)(ULONG)s->spool[0];
        fmtArgs[2] = (APTR)(ULONG)s->spool[1];
        fmtArgs[3] = (APTR)(ULONG)s->spool[2];
        fmtArgs[4] = (APTR)(ULONG)s->spool[3];
        VSNPrintf((STRPTR)line, sizeof(line),
            (CONST_STRPTR)"pictdt: spool %lu bytes sig %02lx %02lx %02lx %02lx\n",
            fmtArgs);
        pictdt_dbg(line);
    }

    s->dto = pictdt_open_dto(s);
    if (s->dto == NULL) {
        return MTERROR_INVALID_DATA;
    }

    if (!pictdt_layout(s->dto)) {
        pictdt_dbg("pictdt: DTM_PROCLAYOUT failed\n");
        pictdt_dispose_dto(s);
        return MTERROR_INVALID_DATA;
    }
    pictdt_dbg("pictdt: layout ok\n");

    w = 0;
    h = 0;
    if (!pictdt_read_size(s->dto, &w, &h)) {
        pictdt_dbg("pictdt: bad NominalHoriz/BitMapHeader\n");
        pictdt_dispose_dto(s);
        return MTERROR_INVALID_DATA;
    }
    s->width = w;
    s->height = h;

    if (!pictdt_probe_format(s)) {
        pictdt_dispose_dto(s);
        return MTERROR_NOT_AVAILABLE;
    }

    {
        UBYTE line[64];

        APTR fmtArgs[3];

        fmtArgs[0] = (APTR)s->width;
        fmtArgs[1] = (APTR)s->height;
        fmtArgs[2] = (APTR)s->bpp;
        VSNPrintf((STRPTR)line, sizeof(line),
            (CONST_STRPTR)"pictdt: %lux%lu bpp=%lu\n", fmtArgs);
        pictdt_dbg(line);
    }

    s->header_done = TRUE;
    return MTERROR_OK;
}

static LONG
pictdt_decode_i(struct PictdtSession *s)
{
    struct pdtBlitPixelArray *pbpa;
    UBYTE *chunk;
    ULONG rowbytes;
    ULONG y0;
    ULONG thisrows;
    ULONG y;
    LONG ok;

    if (s == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    if (s->aborted) {
        return MTERROR_ABORTED;
    }
    if (!s->header_done) {
        ok = pictdt_header_i(s);
        if (ok != MTERROR_OK) {
            return ok;
        }
    }
    if (s->decoded) {
        return MTERROR_OK;
    }
    if (s->dto == NULL || MediaTypesBase == NULL) {
        return MTERROR_NOT_AVAILABLE;
    }

    pbpa = (struct pdtBlitPixelArray *)AllocVec(
        sizeof(struct pdtBlitPixelArray), MEMF_PUBLIC | MEMF_CLEAR);
    if (pbpa == NULL) {
        return MTERROR_NO_MEMORY;
    }
    rowbytes = s->rowmod != 0 ? s->rowmod : (s->width * s->bpp);
    chunk = (UBYTE *)AllocVec(rowbytes * PICTDT_CHUNK_ROWS,
        MEMF_PUBLIC | MEMF_CLEAR);
    if (chunk == NULL) {
        FreeVec(pbpa);
        return MTERROR_NO_MEMORY;
    }

    for (y0 = 0; y0 < s->height; y0 += PICTDT_CHUNK_ROWS) {
        if (s->aborted) {
            FreeVec(chunk);
            FreeVec(pbpa);
            return MTERROR_ABORTED;
        }
        thisrows = PICTDT_CHUNK_ROWS;
        if (y0 + thisrows > s->height) {
            thisrows = s->height - y0;
        }
        pbpa->MethodID = PDTM_READPIXELARRAY;
        pbpa->pbpa_PixelData = chunk;
        pbpa->pbpa_PixelFormat = s->pixfmt;
        pbpa->pbpa_PixelArrayMod = rowbytes;
        pbpa->pbpa_Left = 0;
        pbpa->pbpa_Top = y0;
        pbpa->pbpa_Width = s->width;
        pbpa->pbpa_Height = thisrows;
        if (!DoMethodA(s->dto, (Msg)pbpa)) {
            pictdt_dbg("pictdt: READPIXELARRAY failed\n");
            FreeVec(chunk);
            FreeVec(pbpa);
            return MTERROR_NOT_AVAILABLE;
        }
        /* WriteMTImageRowsA copies width*bpp; pass rowmod as source stride. */
        for (y = 0; y < thisrows; y++) {
            if (WriteMTImageRowsA(s->image, y0 + y, y0 + y + 1,
                chunk + y * rowbytes, rowbytes) != MTERROR_OK) {
                FreeVec(chunk);
                FreeVec(pbpa);
                return MTERROR_NO_MEMORY;
            }
        }
    }

    FreeVec(chunk);
    FreeVec(pbpa);
    pictdt_dispose_dto(s);
    if (s->tempPath != NULL) {
        DeleteFile(s->tempPath);
        FreeVec(s->tempPath);
        s->tempPath = NULL;
    }
    if (s->spool != NULL) {
        FreeVec(s->spool);
        s->spool = NULL;
        s->spool_len = 0;
        s->spool_cap = 0;
    }
    s->decoded = TRUE;
    pictdt_dbg("pictdt: decode complete\n");
    return MTERROR_OK;
}

static void
pictdt_close_i(struct PictdtSession *s)
{
    if (s == NULL) {
        return;
    }
    pictdt_dispose_dto(s);
    if (s->tempPath != NULL) {
        DeleteFile(s->tempPath);
        FreeVec(s->tempPath);
        s->tempPath = NULL;
    }
    if (s->spool != NULL) {
        FreeVec(s->spool);
        s->spool = NULL;
    }
    s->spool_len = 0;
    s->spool_cap = 0;
}

static LONG __STDARGS__ __SAVE_DS__
pictdt_header(APTR session)
{
    return pictdt_header_i((struct PictdtSession *)session);
}

static LONG __STDARGS__ __SAVE_DS__
pictdt_decode(APTR session, struct MTDecodeRequest *req)
{
    (void)req;
    return pictdt_decode_i((struct PictdtSession *)session);
}

static VOID __STDARGS__ __SAVE_DS__
pictdt_abort(APTR session)
{
    struct PictdtSession *s;

    s = (struct PictdtSession *)session;
    if (s != NULL) {
        s->aborted = TRUE;
    }
}

static VOID __STDARGS__ __SAVE_DS__
pictdt_close(APTR session)
{
    pictdt_close_i((struct PictdtSession *)session);
}

struct MTDecoderIface *
PictdtCreateDecoder(struct MTSource *src, struct MTImage *img)
{
    struct PictdtSession *s;

    s = (struct PictdtSession *)AllocVec(sizeof(struct PictdtSession),
        MEMF_PUBLIC | MEMF_CLEAR);
    if (s == NULL) {
        return NULL;
    }
    s->source = src;
    s->image = img;
    s->iface.mdi_Version = MTDI_VERSION;
    s->iface.mdi_Session = s;
    s->iface.mdi_Source = src;
    s->iface.mdi_Image = img;
    s->iface.mdi_Header = pictdt_header;
    s->iface.mdi_Decode = pictdt_decode;
    s->iface.mdi_Encode = NULL;
    s->iface.mdi_Metadata = NULL;
    s->iface.mdi_Abort = pictdt_abort;
    s->iface.mdi_Close = pictdt_close;
    return &s->iface;
}

VOID
PictdtFreeDecoder(struct MTDecoderIface *iface)
{
    struct PictdtSession *s;

    if (iface == NULL) {
        return;
    }
    s = (struct PictdtSession *)iface->mdi_Session;
    if (s != NULL) {
        pictdt_close_i(s);
        FreeVec(s);
    }
}
