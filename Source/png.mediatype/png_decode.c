/*
 * png_decode.c - libpng decoder session for png.mediatype (V51).
 *
 * Writes Fast RGB24 or RGBA32 (alpha / tRNS kept) into MTImage via
 * WriteMTImageRowsA. I/O uses PeekMTSource / ConsumeMTSource /
 * WaitMTSource (no byte-at-a-time).
 *
 * Stack policy: session state, row buffers, and libpng/zlib working
 * memory are AllocVec/heap only.  libpng is built with heap create
 * temps, no floating point, and heap inflate scratch (see pnglibconf.h
 * / png_create_png_struct).  Decode runs on the MTDecode worker.
 *
 * Calling conventions (clib/compiler-specific.h):
 *   __ASM__ requires __REG__ on EVERY parameter — never use bare __ASM__.
 *   mdi_* vectors are called from mediatypes.library (stack / no PARMS=REG)
 *     → __STDARGS__ __SAVE_DS__
 *   libpng callbacks are called from libpng (this module PARMS=REG)
 *     → __SAVE_DS__ only (register parms match libpng)
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <exec/lists.h>
#include <proto/exec.h>
#include <proto/utility.h>
#include <proto/dos.h>
#include <proto/alib.h>
#include <proto/intuition.h>
#include <setjmp.h>
#include <libraries/mediatypes.h>
#include <libraries/metadataclass.h>
#include <libraries/mtdecoder.h>
#include <libraries/mtimage.h>
#include <libraries/mtsource.h>
#include <mediatypes/compiler.h>

#include <mediatypes/mt_amiga.h>
#include "png.h"
#include "mt_png_pragmas.h"
#include "png_class.h"

struct PngSession
{
    struct MTDecoderIface  iface;
    struct MTSource       *source;
    struct MTImage        *image;
    png_structp            png;
    png_infop              info;
    ULONG                  width;
    ULONG                  height;
    ULONG                  rowbytes;
    ULONG                  passes;
    UBYTE                 *rowbuf;
    LONG                   aborted;
    LONG                   header_done;
    struct MinList         pending;      /* MTMetadata awaiting publish */
    LONG                   pending_ok;
    int                    text_seen;    /* png_get_text index already queued */
    ULONG                  meta_bits;    /* which ancillary chunks queued */
    UBYTE                  lineBuf[160]; /* format scratch (not stack) */
    UBYTE                  keyBuf[96];
};

#define PNG_META_TIME   (1UL << 0)
#define PNG_META_PHYS   (1UL << 1)
#define PNG_META_SRGB   (1UL << 2)
#define PNG_META_ICCP   (1UL << 3)
#define PNG_META_EXIF   (1UL << 4)

extern struct ExecBase *SysBase;

/* libpng ↔ PARMS=REG: saveds only (no __ASM__ without __REG__). */
static void * __SAVE_DS__ png_malloc_fn(png_structp png, png_alloc_size_t size);
static void __SAVE_DS__ png_free_fn(png_structp png, void *ptr);
static void __SAVE_DS__ png_read_fn(png_structp png, png_bytep data, png_size_t length);

/* mediatypes mdi_* ↔ stack: stdargs + saveds. */
static LONG __STDARGS__ __SAVE_DS__ png_header(APTR session);
static LONG __STDARGS__ __SAVE_DS__ png_decode(APTR session, struct MTDecodeRequest *req);
static LONG __STDARGS__ __SAVE_DS__ png_encode(APTR session, struct MTEncodeRequest *req);
static LONG __STDARGS__ __SAVE_DS__ png_metadata(APTR session, ULONG flags);
static VOID __STDARGS__ __SAVE_DS__ png_abort(APTR session);
static VOID __STDARGS__ __SAVE_DS__ png_close(APTR session);

static void png_close_i(struct PngSession *s);
static void png_fail_cleanup(struct PngSession *s);
static LONG png_header_i(struct PngSession *s);
static void png_pending_init(struct PngSession *s);
static void png_pending_dispose(struct PngSession *s);
static void png_queue_entry(struct PngSession *s, struct MTMetadata *m);
static void png_queue_string(struct PngSession *s, ULONG id,
    CONST_STRPTR key, CONST_STRPTR val);
static void png_queue_binary(struct PngSession *s, ULONG id,
    CONST_STRPTR key, CONST_STRPTR mime, APTR data, ULONG len);
static ULONG png_key_to_mmd(CONST_STRPTR key);
static void png_collect_metadata(struct PngSession *s);
static void png_publish_metadata(struct PngSession *s);

static void * __SAVE_DS__
png_malloc_fn(png_structp png, png_alloc_size_t size)
{
    ULONG *blk;

    (void)png;
    if (size == 0 || size > 0x00FFFFFFUL) {
        return NULL;
    }
    blk = (ULONG *)AllocVec((ULONG)size + sizeof(ULONG), MEMF_PUBLIC | MEMF_CLEAR);
    if (blk == NULL) {
        return NULL;
    }
    blk[0] = (ULONG)size + sizeof(ULONG);
    return (void *)(blk + 1);
}

static void __SAVE_DS__
png_free_fn(png_structp png, void *ptr)
{
    ULONG *blk;

    (void)png;
    if (ptr == NULL) {
        return;
    }
    blk = ((ULONG *)ptr) - 1;
    FreeVec(blk);
}

static void __SAVE_DS__
png_read_fn(png_structp png, png_bytep data, png_size_t length)
{
    struct PngSession *s;
    ULONG need;
    ULONG got;
    ULONG avail;
    APTR win;
    UBYTE *out;

    s = (struct PngSession *)png_get_io_ptr(png);
    if (s == NULL || s->aborted) {
        png_error(png, "abort");
    }
    need = (ULONG)length;
    out = (UBYTE *)data;
    while (need > 0) {
        avail = 0;
        win = PeekMTSource(s->source, &avail);
        if (win == NULL || avail == 0) {
            LONG wrc;

            wrc = WaitMTSource(s->source, 1, 0);
            if (wrc <= 0) {
                png_error(png, "eof");
            }
            win = PeekMTSource(s->source, &avail);
            if (win == NULL || avail == 0) {
                png_error(png, "eof");
            }
        }
        got = avail;
        if (got > need) {
            got = need;
        }
        CopyMem(win, out, got);
        ConsumeMTSource(s->source, got);
        out += got;
        need -= got;
    }
}

static void
png_pending_init(struct PngSession *s)
{
    if (s == NULL || s->pending_ok) {
        return;
    }
    NewList((struct List *)&s->pending);
    s->pending_ok = TRUE;
    s->text_seen = 0;
    s->meta_bits = 0;
}

static void
png_pending_dispose(struct PngSession *s)
{
    struct MinNode *n;
    struct MinNode *next;
    struct MTMetadata *m;

    if (s == NULL || !s->pending_ok) {
        return;
    }
    for (n = s->pending.mlh_Head; n->mln_Succ != NULL; n = next) {
        next = n->mln_Succ;
        m = (struct MTMetadata *)n;
        Remove((struct Node *)&m->mm_Node);
        DisposeMTMetadata(m);
    }
    s->pending_ok = FALSE;
}

static void
png_queue_entry(struct PngSession *s, struct MTMetadata *m)
{
    if (s == NULL || m == NULL) {
        return;
    }
    png_pending_init(s);
    if (!s->pending_ok) {
        DisposeMTMetadata(m);
        return;
    }
    AddTail((struct List *)&s->pending, (struct Node *)&m->mm_Node);
}

static ULONG
png_key_to_mmd(CONST_STRPTR key)
{
    if (key == NULL) {
        return MAKE_ID('t', 'E', 'X', 't');
    }
    if (MT_StrCmp((char *)key, "Title") == 0) {
        return MMD_Title;
    }
    if (MT_StrCmp((char *)key, "Author") == 0) {
        return MMD_Author;
    }
    if (MT_StrCmp((char *)key, "Description") == 0) {
        return MMD_Description;
    }
    if (MT_StrCmp((char *)key, "Copyright") == 0) {
        return MMD_Copyright;
    }
    if (MT_StrCmp((char *)key, "Creation Time") == 0) {
        return MMD_CreationDate;
    }
    if (MT_StrCmp((char *)key, "Software") == 0) {
        return MMD_Producer;
    }
    if (MT_StrCmp((char *)key, "Disclaimer") == 0) {
        return MMD_Annotation;
    }
    if (MT_StrCmp((char *)key, "Warning") == 0) {
        return MMD_Comment;
    }
    if (MT_StrCmp((char *)key, "Source") == 0) {
        return MMD_Source;
    }
    if (MT_StrCmp((char *)key, "Comment") == 0) {
        return MMD_Comment;
    }
    return MAKE_ID('t', 'E', 'X', 't');
}

static void
png_queue_string(struct PngSession *s, ULONG id, CONST_STRPTR key,
    CONST_STRPTR val)
{
    struct MTMetadata *m;

    if (s == NULL || val == NULL || val[0] == '\0') {
        return;
    }
    if (MediaTypesBase == NULL) {
        return;
    }
    m = AllocMTMetadata(
        MMA_ID, id,
        MMA_Type, MMVT_STRING,
        MMA_StringVal, (ULONG)val,
        MMA_NativeKey, (ULONG)(key ? key : (CONST_STRPTR)""),
        MMA_Flags, MMF_READONLY | MMF_EXTRACTED,
        TAG_END);
    if (m != NULL) {
        png_queue_entry(s, m);
    }
}

static void
png_queue_binary(struct PngSession *s, ULONG id, CONST_STRPTR key,
    CONST_STRPTR mime, APTR data, ULONG len)
{
    struct MTMetadata *m;

    if (s == NULL || data == NULL || len == 0) {
        return;
    }
    if (MediaTypesBase == NULL) {
        return;
    }
    m = AllocMTMetadata(
        MMA_ID, id,
        MMA_Type, MMVT_BINARY,
        MMA_Data, (ULONG)data,
        MMA_Length, len,
        MMA_NativeKey, (ULONG)(key ? key : (CONST_STRPTR)""),
        MMA_MIME, (ULONG)(mime ? mime : (CONST_STRPTR)"application/octet-stream"),
        MMA_Flags, MMF_READONLY | MMF_EXTRACTED,
        TAG_END);
    if (m != NULL) {
        png_queue_entry(s, m);
    }
}

/*
 * Pull every ancillary metadata record libpng has parsed so far into the
 * session pending list.  Safe to call after png_read_info and again after
 * png_read_end (trailing tEXt/iTXt).  BOOPSI Set is deferred to publish.
 */
static void
png_collect_metadata(struct PngSession *s)
{
    png_textp text;
    int num;
    int i;
    png_timep mod_time;
    png_uint_32 res_x;
    png_uint_32 res_y;
    int unit_type;
    int srgb_intent;
    png_charp iccp_name;
    int iccp_compression;
    png_bytep iccp_profile;
    png_uint_32 iccp_proflen;
    png_bytep exif;
    png_uint_32 exif_len;

    if (s == NULL || s->png == NULL || s->info == NULL) {
        return;
    }
    png_pending_init(s);

    text = NULL;
    num = 0;
    png_get_text(s->png, s->info, &text, &num);
    if (text != NULL) {
        for (i = s->text_seen; i < num; i++) {
            CONST_STRPTR key;
            CONST_STRPTR val;
            CONST_STRPTR lang;

            key = (CONST_STRPTR)text[i].key;
            val = (CONST_STRPTR)text[i].text;
            lang = NULL;
#ifdef PNG_iTXt_SUPPORTED
            if (text[i].lang != NULL && text[i].lang[0] != '\0') {
                lang = (CONST_STRPTR)text[i].lang;
            }
#endif
            if (key == NULL) {
                key = "tEXt";
            }
            if (lang != NULL) {
                APTR fmtArgs[2];

                fmtArgs[0] = (APTR)key;
                fmtArgs[1] = (APTR)lang;
                VSNPrintf((STRPTR)s->keyBuf, sizeof(s->keyBuf),
                    (CONST_STRPTR)"%s [%s]", fmtArgs);
                s->keyBuf[sizeof(s->keyBuf) - 1] = '\0';
                key = (CONST_STRPTR)s->keyBuf;
            }
            if (val != NULL && val[0] != '\0') {
                png_queue_string(s, png_key_to_mmd((CONST_STRPTR)text[i].key),
                    key, val);
            }
        }
        s->text_seen = num;
    }

    if ((s->meta_bits & PNG_META_TIME) == 0 &&
        png_get_tIME(s->png, s->info, &mod_time) != 0 &&
        mod_time != NULL) {
        APTR fmtArgs[6];

        fmtArgs[0] = (APTR)(ULONG)mod_time->year;
        fmtArgs[1] = (APTR)(ULONG)mod_time->month;
        fmtArgs[2] = (APTR)(ULONG)mod_time->day;
        fmtArgs[3] = (APTR)(ULONG)mod_time->hour;
        fmtArgs[4] = (APTR)(ULONG)mod_time->minute;
        fmtArgs[5] = (APTR)(ULONG)mod_time->second;
        /* RawDoFmt/VSNPrintf: use %lu (no printf-style %04u). */
        VSNPrintf((STRPTR)s->lineBuf, sizeof(s->lineBuf),
            (CONST_STRPTR)"%lu-%lu-%lu %lu:%lu:%lu", fmtArgs);
        png_queue_string(s, MMD_ModificationDate, "tIME", s->lineBuf);
        s->meta_bits |= PNG_META_TIME;
    }

    if ((s->meta_bits & PNG_META_PHYS) == 0 &&
        png_get_pHYs(s->png, s->info, &res_x, &res_y, &unit_type) != 0) {
        APTR fmtArgs[2];

        fmtArgs[0] = (APTR)(ULONG)res_x;
        fmtArgs[1] = (APTR)(ULONG)res_y;
        if (unit_type == PNG_RESOLUTION_METER) {
            VSNPrintf((STRPTR)s->lineBuf, sizeof(s->lineBuf),
                (CONST_STRPTR)"%lu x %lu pixels/meter", fmtArgs);
        } else {
            VSNPrintf((STRPTR)s->lineBuf, sizeof(s->lineBuf),
                (CONST_STRPTR)"%lu x %lu (unknown unit)", fmtArgs);
        }
        png_queue_string(s, MAKE_ID('p', 'H', 'Y', 's'), "pHYs", s->lineBuf);
        s->meta_bits |= PNG_META_PHYS;
    }

    if ((s->meta_bits & PNG_META_SRGB) == 0 &&
        png_get_sRGB(s->png, s->info, &srgb_intent) != 0) {
        CONST_STRPTR iname;
        APTR fmtArgs[2];

        switch (srgb_intent) {
        case PNG_sRGB_INTENT_PERCEPTUAL: iname = "Perceptual"; break;
        case PNG_sRGB_INTENT_RELATIVE:   iname = "Relative"; break;
        case PNG_sRGB_INTENT_SATURATION: iname = "Saturation"; break;
        case PNG_sRGB_INTENT_ABSOLUTE:   iname = "Absolute"; break;
        default:                         iname = "Unknown"; break;
        }
        fmtArgs[0] = (APTR)iname;
        fmtArgs[1] = (APTR)(LONG)srgb_intent;
        VSNPrintf((STRPTR)s->lineBuf, sizeof(s->lineBuf),
            (CONST_STRPTR)"%s (%ld)", fmtArgs);
        png_queue_string(s, MMD_ColorSpace, "sRGB", s->lineBuf);
        s->meta_bits |= PNG_META_SRGB;
    }

    iccp_name = NULL;
    iccp_profile = NULL;
    iccp_proflen = 0;
    iccp_compression = 0;
    if ((s->meta_bits & PNG_META_ICCP) == 0 &&
        png_get_iCCP(s->png, s->info, &iccp_name, &iccp_compression,
            &iccp_profile, &iccp_proflen) != 0) {
        if (iccp_name != NULL && iccp_name[0] != '\0') {
            png_queue_string(s, MAKE_ID('i', 'C', 'C', 'P'), "iCCP",
                (CONST_STRPTR)iccp_name);
        }
        if (iccp_profile != NULL && iccp_proflen > 0) {
            png_queue_binary(s, MAKE_ID('i', 'C', 'C', 'P'), "iCCP.profile",
                "application/vnd.iccprofile",
                (APTR)iccp_profile, (ULONG)iccp_proflen);
        }
        s->meta_bits |= PNG_META_ICCP;
    }

    exif = NULL;
    exif_len = 0;
    if ((s->meta_bits & PNG_META_EXIF) == 0 &&
        png_get_eXIf_1(s->png, s->info, &exif_len, &exif) != 0 &&
        exif != NULL && exif_len > 0) {
        png_queue_binary(s, MAKE_ID('e', 'X', 'I', 'f'), "eXIf",
            "application/octet-stream", (APTR)exif, (ULONG)exif_len);
        s->meta_bits |= PNG_META_EXIF;
    }
}

static void
png_publish_metadata(struct PngSession *s)
{
    Object *o;
    struct MinNode *n;
    struct MinNode *next;
    struct MTMetadata *m;
    struct TagItem ready[2];

    if (s == NULL || !s->pending_ok) {
        return;
    }
    o = (Object *)s->iface.mdi_Object;
    if (o == NULL || MediaTypesBase == NULL) {
        png_pending_dispose(s);
        return;
    }
    for (n = s->pending.mlh_Head; n->mln_Succ != NULL; n = next) {
        next = n->mln_Succ;
        m = (struct MTMetadata *)n;
        Remove((struct Node *)&m->mm_Node);
        SetMTMetadata(o, m, TAG_END);
        DisposeMTMetadata(m);
    }
    s->pending_ok = FALSE;
    ready[0].ti_Tag = MTA_MetadataReady;
    ready[0].ti_Data = TRUE;
    ready[1].ti_Tag = TAG_END;
    SetAttrsA(o, ready);
}

static void
png_fail_cleanup(struct PngSession *s)
{
    if (s == NULL) {
        return;
    }
    if (s->png != NULL) {
        png_destroy_read_struct(&s->png, s->info ? &s->info : NULL, NULL);
        s->png = NULL;
        s->info = NULL;
    }
    if (s->rowbuf != NULL) {
        FreeVec(s->rowbuf);
        s->rowbuf = NULL;
    }
}

static void
png_close_i(struct PngSession *s)
{
    if (s == NULL) {
        return;
    }
    if (s->png != NULL) {
        png_destroy_read_struct(&s->png, s->info ? &s->info : NULL, NULL);
        s->png = NULL;
        s->info = NULL;
    }
    if (s->rowbuf != NULL) {
        FreeVec(s->rowbuf);
        s->rowbuf = NULL;
    }
}

static LONG
png_header_i(struct PngSession *s)
{
    png_uint_32 w, h;
    int bitdepth, colortype, interlace;
    LONG rc;

    if (s == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    if (s->iface.mdi_Source != NULL) {
        s->source = s->iface.mdi_Source;
    }
    if (s->iface.mdi_Image != NULL) {
        s->image = s->iface.mdi_Image;
    }
    if (s->source == NULL || s->image == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    if (s->header_done) {
        return MTERROR_OK;
    }

    s->png = png_create_read_struct_2(PNG_LIBPNG_VER_STRING, s,
        NULL, NULL, s, png_malloc_fn, png_free_fn);
    if (s->png == NULL) {
        return MTERROR_NO_MEMORY;
    }
    s->info = png_create_info_struct(s->png);
    if (s->info == NULL) {
        png_fail_cleanup(s);
        return MTERROR_NO_MEMORY;
    }

    if (setjmp(png_jmpbuf(s->png))) {
        png_fail_cleanup(s);
        return MTERROR_INVALID_DATA;
    }

    png_set_read_fn(s->png, s, png_read_fn);
    png_read_info(s->png, s->info);
    png_get_IHDR(s->png, s->info, &w, &h, &bitdepth, &colortype,
        &interlace, NULL, NULL);

    {
        int need_alpha;
        ULONG fmt;

        need_alpha = 0;
        if ((colortype & PNG_COLOR_MASK_ALPHA) != 0) {
            need_alpha = 1;
        }
        if (png_get_valid(s->png, s->info, PNG_INFO_tRNS)) {
            need_alpha = 1;
            png_set_tRNS_to_alpha(s->png);
        }

        if (colortype == PNG_COLOR_TYPE_PALETTE) {
            png_set_palette_to_rgb(s->png);
        }
        if (colortype == PNG_COLOR_TYPE_GRAY && bitdepth < 8) {
            png_set_expand_gray_1_2_4_to_8(s->png);
        }
        if (bitdepth == 16) {
            png_set_strip_16(s->png);
        }
        if (colortype == PNG_COLOR_TYPE_GRAY ||
            colortype == PNG_COLOR_TYPE_GRAY_ALPHA) {
            png_set_gray_to_rgb(s->png);
        }
        /* Keep alpha for web-style transparency → MTIF_HAS_ALPHA / mask. */
        if (!need_alpha) {
            png_set_strip_alpha(s->png);
        }

        s->passes = (ULONG)png_set_interlace_handling(s->png);
        if (s->passes == 0) {
            s->passes = 1;
        }
        png_read_update_info(s->png, s->info);

        s->width = (ULONG)w;
        s->height = (ULONG)h;
        if (s->width == 0 || s->height == 0) {
            png_fail_cleanup(s);
            return MTERROR_INVALID_DATA;
        }
        s->rowbytes = (ULONG)png_get_rowbytes(s->png, s->info);
        s->rowbuf = (UBYTE *)AllocVec(s->rowbytes + 16, MEMF_PUBLIC | MEMF_CLEAR);
        if (s->rowbuf == NULL) {
            png_fail_cleanup(s);
            return MTERROR_NO_MEMORY;
        }

        if (need_alpha || png_get_channels(s->png, s->info) >= 4) {
            fmt = MTPF_RGBA32;
            s->image->mti_Flags |= MTIF_HAS_ALPHA;
        } else {
            fmt = MTPF_RGB24;
        }

        rc = SetMTImageGeometryA(s->image, s->width, s->height, fmt);
        if (rc != MTERROR_OK) {
            png_fail_cleanup(s);
            return rc;
        }
        /* Ancillary chunks before IDAT (tEXt / tIME / pHYs / …). */
        png_collect_metadata(s);
        s->header_done = TRUE;
        return MTERROR_OK;
    }
}

static LONG __STDARGS__ __SAVE_DS__
png_header(APTR session)
{
    return png_header_i((struct PngSession *)session);
}

/*
 * Metadata-only: parse through IHDR + ancillary chunks before IDAT.
 * No colour transforms, row buffer, or MTImage geometry.
 */
static LONG
png_metadata_i(struct PngSession *s)
{
    if (s == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    if (s->iface.mdi_Source != NULL) {
        s->source = s->iface.mdi_Source;
    }
    if (s->source == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    if (s->meta_bits != 0 && s->png != NULL) {
        return MTERROR_OK;
    }

    s->png = png_create_read_struct_2(PNG_LIBPNG_VER_STRING, s,
        NULL, NULL, s, png_malloc_fn, png_free_fn);
    if (s->png == NULL) {
        return MTERROR_NO_MEMORY;
    }
    s->info = png_create_info_struct(s->png);
    if (s->info == NULL) {
        png_fail_cleanup(s);
        return MTERROR_NO_MEMORY;
    }

    if (setjmp(png_jmpbuf(s->png))) {
        png_fail_cleanup(s);
        return MTERROR_INVALID_DATA;
    }

    png_set_read_fn(s->png, s, png_read_fn);
    png_read_info(s->png, s->info);
    png_collect_metadata(s);
    return MTERROR_OK;
}

static LONG __STDARGS__ __SAVE_DS__
png_metadata(APTR session, ULONG flags)
{
    (void)flags;
    return png_metadata_i((struct PngSession *)session);
}

static LONG __STDARGS__ __SAVE_DS__
png_decode(APTR session, struct MTDecodeRequest *req)
{
    struct PngSession *s;
    ULONG y;
    ULONG pass;
    ULONG passes;
    LONG rc;

    s = (struct PngSession *)session;
    if (s == NULL || s->png == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    if (!s->header_done) {
        rc = png_header_i(s);
        if (rc != MTERROR_OK) {
            return rc;
        }
    }
    if (setjmp(png_jmpbuf(s->png))) {
        return MTERROR_INVALID_DATA;
    }

    (void)req;
    passes = s->passes;
    if (passes == 0) {
        passes = 1;
    }

    /*
     * Adam7: png_read_row only fills this pass's pixels and leaves rows
     * outside the pass untouched, so the row buffer must be seeded from
     * the master or earlier passes are overwritten with stale data.
     */
    for (pass = 0; pass < passes; pass++) {
        for (y = 0; y < s->height; y++) {
            if (s->aborted) {
                return MTERROR_ABORTED;
            }
            if (passes > 1) {
                if (!PNG_ROW_IN_INTERLACE_PASS(y, pass)) {
                    png_read_row(s->png, s->rowbuf, NULL);
                    continue;
                }
                if (s->image->mti_Master != NULL) {
                    CopyMem((UBYTE *)s->image->mti_Master + y * s->rowbytes,
                        s->rowbuf, s->rowbytes);
                }
            }
            png_read_row(s->png, s->rowbuf, NULL);
            if (WriteMTImageRowsA(s->image, y, y + 1, s->rowbuf, s->rowbytes)
                != MTERROR_OK) {
                return MTERROR_NO_MEMORY;
            }
        }
    }
    png_read_end(s->png, s->info);
    /* Trailing text / eXIf after IDAT. */
    png_collect_metadata(s);
    return MTERROR_OK;
}

static LONG __STDARGS__ __SAVE_DS__
png_encode(APTR session, struct MTEncodeRequest *req)
{
    struct PngSession *s;
    BPTR fh;

    s = (struct PngSession *)session;
    if (s == NULL || req == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    if ((req->mer_Flags & MERF_FILEHANDLE) == 0 || req->mer_Sink == NULL) {
        return MTERROR_NOT_AVAILABLE;
    }
    fh = (BPTR)req->mer_Sink;
    if (s->iface.mdi_Image != NULL) {
        s->image = s->iface.mdi_Image;
    }
    return PngEncodeImageA(s->image, fh, req->mer_AttrList);
}

static VOID __STDARGS__ __SAVE_DS__
png_abort(APTR session)
{
    struct PngSession *s;

    s = (struct PngSession *)session;
    if (s != NULL) {
        s->aborted = TRUE;
    }
}

static VOID __STDARGS__ __SAVE_DS__
png_close(APTR session)
{
    png_close_i((struct PngSession *)session);
}

struct MTDecoderIface *
PngCreateDecoder(struct MTSource *src, struct MTImage *img)
{
    struct PngSession *s;

    s = (struct PngSession *)AllocVec(sizeof(struct PngSession),
        MEMF_PUBLIC | MEMF_CLEAR);
    if (s == NULL) {
        return NULL;
    }
    s->source = src;
    s->image = img;
    png_pending_init(s);
    s->iface.mdi_Version = MTDI_VERSION;
    s->iface.mdi_Session = s;
    s->iface.mdi_Source = src;
    s->iface.mdi_Image = img;
    s->iface.mdi_Header = png_header;
    s->iface.mdi_Decode = png_decode;
    s->iface.mdi_Encode = png_encode;
    s->iface.mdi_Metadata = png_metadata;
    s->iface.mdi_Abort = png_abort;
    s->iface.mdi_Close = png_close;
    return &s->iface;
}

VOID
PngFreeDecoder(struct MTDecoderIface *iface)
{
    struct PngSession *s;

    if (iface == NULL) {
        return;
    }
    s = (struct PngSession *)iface->mdi_Session;
    if (s != NULL) {
        /*
         * Publish on the submitter task (RELEASEDECODER).  SetMTMetadata
         * uses BOOPSI; never do that from an async worker.
         */
        png_publish_metadata(s);
        png_close_i(s);
        png_pending_dispose(s);
        FreeVec(s);
    }
}
