/*
 * jpeg_decode.c - libjpeg decoder session for jpeg.mediatype (V51).
 *
 * Writes Fast RGB24 into MTImage via WriteMTImageRowsA.  I/O uses
 * PeekMTSource / ConsumeMTSource / WaitMTSource (no byte-at-a-time).
 *
 * Engine lifted from AWebJfifAPL/jfifsource.c: jpeg_source_mgr over the
 * source stream, setjmp error exit, JCS_RGB output.  Remap / pens stay
 * in DrawMTImageA — this codec never ObtainBestPen.
 *
 * Calling conventions (clib/compiler-specific.h):
 *   mdi_* vectors → __STDARGS__ __SAVE_DS__
 *   libjpeg callbacks (same PARMS=REG module) → __SAVE_DS__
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
#include <proto/mediatypes.h>
#include <mediatypes/compiler.h>

#include <mediatypes/mt_amiga.h>
/* jpeglib.h needs size_t (stddef) and a FILE typedef before include. */
#include <stddef.h>
#define FILE void
#undef GLOBAL
#include "jpeglib.h"
#include "jerror.h"

#include "jpeg_class.h"

struct JpegSession
{
    struct MTDecoderIface           iface;
    struct MTSource                *source;
    struct MTImage                 *image;
    struct jpeg_decompress_struct   cinfo;
    struct jpeg_error_mgr           jerr;
    struct jpeg_source_mgr          jsrc;
    jmp_buf                         jmp;
    LONG                            jmp_valid;
    ULONG                           width;
    ULONG                           height;
    ULONG                           rowbytes;
    UBYTE                          *rowbuf;
    ULONG                           prev_offer; /* Peek window still to Consume */
    LONG                            aborted;
    LONG                            header_done;
    LONG                            decompress_started; /* start_decompress done */
    LONG                            created;
    ULONG                           nat_width;  /* SOF image_width before scale */
    ULONG                           nat_height;
    struct MinList                  pending;    /* MTMetadata awaiting publish */
    LONG                            pending_ok;
    LONG                            meta_done;
    UBYTE                           lineBuf[160];
    UBYTE                           keyBuf[32];
};

#define JPEG_SAVE_LEN   0xffff

static const JOCTET jpeg_exif_sig[6] = {
    'E', 'x', 'i', 'f', 0, 0
};
static const JOCTET jpeg_xmp_sig[29] = {
    'h','t','t','p',':','/','/','n','s','.','a','d','o','b','e','.',
    'c','o','m','/','x','a','p','/','1','.','0','/'
};
static const JOCTET jpeg_irb_sig[13] = {
    'P','h','o','t','o','s','h','o','p',' ','3','.','0'
};

extern struct ExecBase *SysBase;

static void __SAVE_DS__ jpeg_error_exit(j_common_ptr cinfo);
static void __SAVE_DS__ jpeg_src_init(j_decompress_ptr cinfo);
static boolean __SAVE_DS__ jpeg_src_fill(j_decompress_ptr cinfo);
static void __SAVE_DS__ jpeg_src_skip(j_decompress_ptr cinfo, long nbytes);
static void __SAVE_DS__ jpeg_src_term(j_decompress_ptr cinfo);

static LONG __STDARGS__ __SAVE_DS__ jpeg_header(APTR session);
static LONG __STDARGS__ __SAVE_DS__ jpeg_decode(APTR session,
    struct MTDecodeRequest *req);
static LONG __STDARGS__ __SAVE_DS__ jpeg_encode(APTR session,
    struct MTEncodeRequest *req);
static LONG __STDARGS__ __SAVE_DS__ jpeg_metadata(APTR session, ULONG flags);
static VOID __STDARGS__ __SAVE_DS__ jpeg_abort(APTR session);
static VOID __STDARGS__ __SAVE_DS__ jpeg_close(APTR session);

static void jpeg_close_i(struct JpegSession *s);
static LONG jpeg_header_i(struct JpegSession *s, struct MTDecodeRequest *req,
    LONG meta_only);
static void jpeg_pending_init(struct JpegSession *s);
static void jpeg_pending_dispose(struct JpegSession *s);
static void jpeg_queue_entry(struct JpegSession *s, struct MTMetadata *m);
static void jpeg_queue_string(struct JpegSession *s, ULONG id,
    CONST_STRPTR key, CONST_STRPTR val);
static void jpeg_queue_binary(struct JpegSession *s, ULONG id,
    CONST_STRPTR key, CONST_STRPTR mime, APTR data, ULONG len);
static void jpeg_queue_com(struct JpegSession *s, jpeg_saved_marker_ptr m);
static void jpeg_collect_metadata(struct JpegSession *s);
static void jpeg_publish_metadata(struct JpegSession *s);

static void __SAVE_DS__
jpeg_error_exit(j_common_ptr cinfo)
{
    struct JpegSession *s;

    s = (struct JpegSession *)cinfo->client_data;
    if (s != NULL && s->jmp_valid) {
        longjmp(s->jmp, 1);
    }
}

static void __SAVE_DS__
jpeg_src_init(j_decompress_ptr cinfo)
{
    (void)cinfo;
}

/*
 * libjpeg only calls fill when bytes_in_buffer is 0, so the previous
 * Peek window was fully read — Consume it, then offer the next window.
 */
static boolean __SAVE_DS__
jpeg_src_fill(j_decompress_ptr cinfo)
{
    struct JpegSession *s;
    ULONG avail;
    APTR win;
    LONG wrc;
    static UBYTE eoibuf[2];

    s = (struct JpegSession *)cinfo->client_data;
    if (s == NULL || s->aborted || s->source == NULL) {
        eoibuf[0] = 0xFF;
        eoibuf[1] = JPEG_EOI;
        cinfo->src->next_input_byte = eoibuf;
        cinfo->src->bytes_in_buffer = 2;
        return TRUE;
    }

    if (s->prev_offer > 0) {
        ConsumeMTSource(s->source, s->prev_offer);
        s->prev_offer = 0;
    }

    for (;;) {
        avail = 0;
        win = PeekMTSource(s->source, &avail);
        if (win != NULL && avail > 0) {
            cinfo->src->next_input_byte = (const JOCTET *)win;
            cinfo->src->bytes_in_buffer = (size_t)avail;
            s->prev_offer = avail;
            return TRUE;
        }
        wrc = WaitMTSource(s->source, 1, 0);
        if (wrc <= 0) {
            eoibuf[0] = 0xFF;
            eoibuf[1] = JPEG_EOI;
            cinfo->src->next_input_byte = eoibuf;
            cinfo->src->bytes_in_buffer = 2;
            s->prev_offer = 0;
            return TRUE;
        }
    }
}

static void __SAVE_DS__
jpeg_src_skip(j_decompress_ptr cinfo, long nbytes)
{
    long left;
    long take;

    /*
     * Only advance libjpeg's buffer pointers.  Consume stays with fill
     * (whole window when empty) and term (partial window at end).
     */
    left = nbytes;
    while (left > 0) {
        if (cinfo->src->bytes_in_buffer == 0) {
            (void)jpeg_src_fill(cinfo);
            if (cinfo->src->bytes_in_buffer == 0) {
                return;
            }
        }
        take = (long)cinfo->src->bytes_in_buffer;
        if (take > left) {
            take = left;
        }
        cinfo->src->next_input_byte += take;
        cinfo->src->bytes_in_buffer -= (size_t)take;
        left -= take;
    }
}

static void __SAVE_DS__
jpeg_src_term(j_decompress_ptr cinfo)
{
    struct JpegSession *s;
    size_t remain;
    ULONG used;

    s = (struct JpegSession *)cinfo->client_data;
    if (s == NULL || s->source == NULL) {
        return;
    }
    /* Consume bytes actually read from the last Peek window. */
    if (s->prev_offer > 0) {
        remain = cinfo->src->bytes_in_buffer;
        if ((ULONG)remain < s->prev_offer) {
            used = s->prev_offer - (ULONG)remain;
            ConsumeMTSource(s->source, used);
        }
        s->prev_offer = 0;
    }
}

static void
jpeg_pending_init(struct JpegSession *s)
{
    if (s == NULL || s->pending_ok) {
        return;
    }
    NewList((struct List *)&s->pending);
    s->pending_ok = TRUE;
}

static void
jpeg_pending_dispose(struct JpegSession *s)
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
jpeg_queue_entry(struct JpegSession *s, struct MTMetadata *m)
{
    if (s == NULL || m == NULL) {
        return;
    }
    jpeg_pending_init(s);
    if (!s->pending_ok) {
        DisposeMTMetadata(m);
        return;
    }
    AddTail((struct List *)&s->pending, (struct Node *)&m->mm_Node);
}

static void
jpeg_queue_string(struct JpegSession *s, ULONG id, CONST_STRPTR key,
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
        jpeg_queue_entry(s, m);
    }
}

static void
jpeg_queue_binary(struct JpegSession *s, ULONG id, CONST_STRPTR key,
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
        jpeg_queue_entry(s, m);
    }
}

static void
jpeg_queue_com(struct JpegSession *s, jpeg_saved_marker_ptr m)
{
    UBYTE *tmp;
    ULONG len;
    ULONG i;

    if (s == NULL || m == NULL || m->data == NULL || m->data_length == 0) {
        return;
    }
    len = (ULONG)m->data_length;
    tmp = (UBYTE *)AllocVec(len + 1, MEMF_PUBLIC | MEMF_CLEAR);
    if (tmp == NULL) {
        return;
    }
    CopyMem(m->data, tmp, len);
    tmp[len] = '\0';
    /* Strip trailing NULs / CR that some writers leave in COM. */
    i = len;
    while (i > 0 && (tmp[i - 1] == '\0' || tmp[i - 1] == '\r' ||
        tmp[i - 1] == '\n' || tmp[i - 1] == ' ')) {
        i--;
        tmp[i] = '\0';
    }
    if (tmp[0] != '\0') {
        jpeg_queue_string(s, MMD_Comment, "COM", tmp);
    }
    FreeVec(tmp);
}

static LONG
jpeg_marker_starts(jpeg_saved_marker_ptr m, const JOCTET *sig, ULONG siglen)
{
    ULONG i;

    if (m == NULL || m->data == NULL || sig == NULL) {
        return FALSE;
    }
    if ((ULONG)m->data_length < siglen) {
        return FALSE;
    }
    for (i = 0; i < siglen; i++) {
        if (m->data[i] != sig[i]) {
            return FALSE;
        }
    }
    return TRUE;
}

/*
 * Walk libjpeg's saved COM / APPn list plus JFIF/Adobe header fields.
 * SetMTMetadata is deferred to publish (submitter task / RELEASEDECODER).
 */
static void
jpeg_collect_metadata(struct JpegSession *s)
{
    jpeg_saved_marker_ptr m;
    int appn;
    CONST_STRPTR unit;

    if (s == NULL || !s->created || s->meta_done) {
        return;
    }
    /* Drop any queue left from a failed earlier header attempt. */
    jpeg_pending_dispose(s);
    jpeg_pending_init(s);

    if (s->cinfo.saw_JFIF_marker) {
        APTR fmtArgs[3];

        fmtArgs[0] = (APTR)(ULONG)s->cinfo.JFIF_major_version;
        fmtArgs[1] = (APTR)(ULONG)s->cinfo.JFIF_minor_version;
        VSNPrintf((STRPTR)s->lineBuf, sizeof(s->lineBuf),
            (CONST_STRPTR)"%lu.%lu", fmtArgs);
        jpeg_queue_string(s, MMD_Version, "JFIF.version", s->lineBuf);

        switch (s->cinfo.density_unit) {
        case 1:  unit = "dpi"; break;
        case 2:  unit = "dpcm"; break;
        default: unit = "aspect"; break;
        }
        fmtArgs[0] = (APTR)(ULONG)s->cinfo.X_density;
        fmtArgs[1] = (APTR)(ULONG)s->cinfo.Y_density;
        fmtArgs[2] = (APTR)unit;
        VSNPrintf((STRPTR)s->lineBuf, sizeof(s->lineBuf),
            (CONST_STRPTR)"%lu x %lu %s", fmtArgs);
        jpeg_queue_string(s, MAKE_ID('J', 'F', 'I', 'F'), "JFIF.density",
            s->lineBuf);
    }

    if (s->cinfo.saw_Adobe_marker) {
        APTR fmtArgs[1];

        fmtArgs[0] = (APTR)(ULONG)s->cinfo.Adobe_transform;
        VSNPrintf((STRPTR)s->lineBuf, sizeof(s->lineBuf),
            (CONST_STRPTR)"transform %lu", fmtArgs);
        jpeg_queue_string(s, MAKE_ID('A', 'd', 'b', 'e'), "Adobe",
            s->lineBuf);
    }

    for (m = s->cinfo.marker_list; m != NULL; m = m->next) {
        if (m->marker == JPEG_COM) {
            jpeg_queue_com(s, m);
            continue;
        }
        if (m->marker < JPEG_APP0 || m->marker > JPEG_APP0 + 15) {
            continue;
        }
        appn = (int)(m->marker - JPEG_APP0);
        {
            APTR fmtArgs[1];

            fmtArgs[0] = (APTR)(LONG)appn;
            VSNPrintf((STRPTR)s->keyBuf, sizeof(s->keyBuf),
                (CONST_STRPTR)"APP%ld", fmtArgs);
        }
        s->keyBuf[sizeof(s->keyBuf) - 1] = '\0';

        if (appn == 1 && jpeg_marker_starts(m, jpeg_exif_sig, 6)) {
            jpeg_queue_binary(s, MAKE_ID('E', 'X', 'I', 'F'), "EXIF",
                "application/octet-stream",
                (APTR)m->data, (ULONG)m->data_length);
            continue;
        }
        if (appn == 1 && jpeg_marker_starts(m, jpeg_xmp_sig, 29)) {
            jpeg_queue_binary(s, MAKE_ID('X', 'M', 'P', ' '), "XMP",
                "application/rdf+xml",
                (APTR)m->data, (ULONG)m->data_length);
            continue;
        }
        if (appn == 13 && jpeg_marker_starts(m, jpeg_irb_sig, 13)) {
            jpeg_queue_binary(s, MAKE_ID('I', 'P', 'T', 'C'), "IPTC",
                "application/octet-stream",
                (APTR)m->data, (ULONG)m->data_length);
            continue;
        }
        if (appn == 0 && m->data != NULL && m->data_length >= 4 &&
            m->data[0] == 'J' && m->data[1] == 'F' &&
            m->data[2] == 'I' && m->data[3] == 'F') {
            /* Already surfaced via saw_JFIF_marker fields. */
            continue;
        }
        if (appn == 14 && m->data != NULL && m->data_length >= 5 &&
            m->data[0] == 'A' && m->data[1] == 'd' &&
            m->data[2] == 'o' && m->data[3] == 'b' && m->data[4] == 'e') {
            continue;
        }
        /* Preserve unknown APPn so nothing embedded is dropped. */
        jpeg_queue_binary(s,
            MAKE_ID('A', 'P',
                (char)('0' + (appn / 10)),
                (char)('0' + (appn % 10))),
            s->keyBuf, "application/octet-stream",
            (APTR)m->data, (ULONG)m->data_length);
    }

    s->meta_done = TRUE;
}

static void
jpeg_publish_metadata(struct JpegSession *s)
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
        jpeg_pending_dispose(s);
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
jpeg_close_i(struct JpegSession *s)
{
    if (s == NULL) {
        return;
    }
    if (s->created) {
        jpeg_destroy_decompress(&s->cinfo);
        s->created = FALSE;
    }
    if (s->rowbuf != NULL) {
        FreeVec(s->rowbuf);
        s->rowbuf = NULL;
    }
    s->header_done = FALSE;
    s->decompress_started = FALSE;
    s->nat_width = 0;
    s->nat_height = 0;
    s->jmp_valid = FALSE;
    /* Allow a later header retry to re-scan markers. */
    s->meta_done = FALSE;
}

static LONG
jpeg_header_i(struct JpegSession *s, struct MTDecodeRequest *req,
    LONG meta_only)
{
    LONG rc;
    int mi;

    (void)req;

    if (s == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    if (s->iface.mdi_Source != NULL) {
        s->source = s->iface.mdi_Source;
    }
    if (s->iface.mdi_Image != NULL) {
        s->image = s->iface.mdi_Image;
    }
    /* Metadata-only needs a source; full Header also needs an MTImage. */
    if (s->source == NULL || (!meta_only && s->image == NULL)) {
        return MTERROR_PARAM_INVALID;
    }
    if (s->header_done && !meta_only) {
        return MTERROR_OK;
    }
    if (meta_only && s->meta_done) {
        return MTERROR_OK;
    }

    s->prev_offer = 0;
    MT_Clear(&s->cinfo, sizeof(s->cinfo));
    MT_Clear(&s->jerr, sizeof(s->jerr));
    MT_Clear(&s->jsrc, sizeof(s->jsrc));

    s->cinfo.err = jpeg_std_error(&s->jerr);
    s->jerr.error_exit = jpeg_error_exit;
    s->cinfo.client_data = s;

    s->jmp_valid = TRUE;
    if (setjmp(s->jmp) != 0) {
        jpeg_close_i(s);
        return MTERROR_INVALID_DATA;
    }

    jpeg_create_decompress(&s->cinfo);
    s->created = TRUE;

    s->jsrc.init_source = jpeg_src_init;
    s->jsrc.fill_input_buffer = jpeg_src_fill;
    s->jsrc.skip_input_data = jpeg_src_skip;
    s->jsrc.resync_to_restart = jpeg_resync_to_restart;
    s->jsrc.term_source = jpeg_src_term;
    s->jsrc.bytes_in_buffer = 0;
    s->jsrc.next_input_byte = NULL;
    s->cinfo.src = &s->jsrc;

    /* Keep COM + all APPn so embedded metadata survives the decode. */
    jpeg_save_markers(&s->cinfo, JPEG_COM, JPEG_SAVE_LEN);
    for (mi = 0; mi < 16; mi++) {
        jpeg_save_markers(&s->cinfo, JPEG_APP0 + mi, JPEG_SAVE_LEN);
    }

    jpeg_read_header(&s->cinfo, TRUE);
    jpeg_collect_metadata(s);

    if (meta_only) {
        /*
         * Extract path: markers are queued; FreeDecoder publishes.
         * Do not set geometry or prepare decompress.
         */
        return MTERROR_OK;
    }

    s->cinfo.out_color_space = JCS_RGB;
    s->cinfo.dct_method = JDCT_IFAST;
    s->cinfo.do_fancy_upsampling = FALSE;
    s->cinfo.do_block_smoothing = FALSE;
    s->cinfo.quantize_colors = FALSE;

    /* Defer scale_num/start_decompress until Decode sees mdr_Out* — the
     * job path always calls Header with no request (1:1 if we started here). */
    s->nat_width = (ULONG)s->cinfo.image_width;
    s->nat_height = (ULONG)s->cinfo.image_height;
    s->width = s->nat_width;
    s->height = s->nat_height;
    if (s->width == 0 || s->height == 0) {
        jpeg_close_i(s);
        return MTERROR_INVALID_DATA;
    }

    rc = SetMTImageGeometryA(s->image, s->width, s->height, MTPF_RGB24);
    if (rc != MTERROR_OK) {
        jpeg_close_i(s);
        return rc;
    }
    s->header_done = TRUE;
    return MTERROR_OK;
}

static LONG __STDARGS__ __SAVE_DS__
jpeg_header(APTR session)
{
    return jpeg_header_i((struct JpegSession *)session, NULL, FALSE);
}

static LONG __STDARGS__ __SAVE_DS__
jpeg_metadata(APTR session, ULONG flags)
{
    (void)flags;
    return jpeg_header_i((struct JpegSession *)session, NULL, TRUE);
}

static LONG __STDARGS__ __SAVE_DS__
jpeg_decode(APTR session, struct MTDecodeRequest *req)
{
    struct JpegSession *s;
    JSAMPROW rowptr[1];
    ULONG y;
    ULONG out_w;
    ULONG out_h;
    ULONG scale_num;
    ULONG scale_denom;
    LONG rc;

    s = (struct JpegSession *)session;
    if (s == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    if (!s->header_done) {
        rc = jpeg_header_i(s, req, FALSE);
        if (rc != MTERROR_OK) {
            return rc;
        }
    }

    s->jmp_valid = TRUE;
    if (setjmp(s->jmp) != 0) {
        return MTERROR_INVALID_DATA;
    }

    if (!s->decompress_started) {
        scale_num = 1;
        scale_denom = 1;
        out_w = 0;
        out_h = 0;
        if (req != NULL) {
            out_w = req->mdr_OutWidth;
            out_h = req->mdr_OutHeight;
        }
        /* DCT scales both axes equally.  Reject non-uniform Out (e.g. CSS
         * width with a fixed HTML height) — BitMapScale after a 1/2 decode
         * would stretch the banner and look corrupted. */
        if (out_w > 0 && out_h > 0 && s->nat_width > 0 && s->nat_height > 0) {
            ULONG a = out_w * s->nat_height;
            ULONG b = out_h * s->nat_width;
            ULONG diff = (a > b) ? (a - b) : (b - a);
            ULONG larger = (a > b) ? a : b;
            if (larger > 0 && diff * 8UL > larger)
                out_w = 0;
        } else {
            out_w = 0;
        }
        if (out_w > 0 && s->nat_width > 0) {
            if (out_w * 8 <= s->nat_width) {
                scale_num = 1;
                scale_denom = 8;
            } else if (out_w * 4 <= s->nat_width) {
                scale_num = 1;
                scale_denom = 4;
            } else if (out_w * 2 <= s->nat_width) {
                scale_num = 1;
                scale_denom = 2;
            }
        }
        s->cinfo.scale_num = (int)scale_num;
        s->cinfo.scale_denom = (int)scale_denom;
        jpeg_start_decompress(&s->cinfo);
        s->width = (ULONG)s->cinfo.output_width;
        s->height = (ULONG)s->cinfo.output_height;
        if (s->width == 0 || s->height == 0) {
            return MTERROR_INVALID_DATA;
        }
        s->rowbytes = s->width * 3;
        if (s->rowbuf != NULL) {
            FreeVec(s->rowbuf);
            s->rowbuf = NULL;
        }
        s->rowbuf = (UBYTE *)AllocVec(s->rowbytes + 16, MEMF_PUBLIC | MEMF_CLEAR);
        if (s->rowbuf == NULL) {
            return MTERROR_NO_MEMORY;
        }
        /* Update geometry if DCT scale changed the raster size. */
        if (s->width != s->nat_width || s->height != s->nat_height) {
            rc = SetMTImageGeometryA(s->image, s->width, s->height, MTPF_RGB24);
            if (rc != MTERROR_OK) {
                return rc;
            }
        }
        s->decompress_started = TRUE;
    }

    rowptr[0] = s->rowbuf;
    while (s->cinfo.output_scanline < s->cinfo.output_height) {
        if (s->aborted) {
            return MTERROR_ABORTED;
        }
        y = (ULONG)s->cinfo.output_scanline;
        if (jpeg_read_scanlines(&s->cinfo, rowptr, 1) != 1) {
            return MTERROR_INVALID_DATA;
        }
        if (WriteMTImageRowsA(s->image, y, y + 1, s->rowbuf, s->rowbytes)
            != MTERROR_OK) {
            return MTERROR_NO_MEMORY;
        }
    }
    jpeg_finish_decompress(&s->cinfo);
    return MTERROR_OK;
}

static LONG __STDARGS__ __SAVE_DS__
jpeg_encode(APTR session, struct MTEncodeRequest *req)
{
    struct JpegSession *s;
    BPTR fh;

    s = (struct JpegSession *)session;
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
    return JpegEncodeImageA(s->image, fh, req->mer_AttrList);
}

static VOID __STDARGS__ __SAVE_DS__
jpeg_abort(APTR session)
{
    struct JpegSession *s;

    s = (struct JpegSession *)session;
    if (s != NULL) {
        s->aborted = TRUE;
    }
}

static VOID __STDARGS__ __SAVE_DS__
jpeg_close(APTR session)
{
    jpeg_close_i((struct JpegSession *)session);
}

struct MTDecoderIface *
JpegCreateDecoder(struct MTSource *src, struct MTImage *img)
{
    struct JpegSession *s;

    s = (struct JpegSession *)AllocVec(sizeof(struct JpegSession),
        MEMF_PUBLIC | MEMF_CLEAR);
    if (s == NULL) {
        return NULL;
    }
    s->source = src;
    s->image = img;
    jpeg_pending_init(s);
    s->iface.mdi_Version = MTDI_VERSION;
    s->iface.mdi_Session = s;
    s->iface.mdi_Source = src;
    s->iface.mdi_Image = img;
    s->iface.mdi_Header = jpeg_header;
    s->iface.mdi_Decode = jpeg_decode;
    s->iface.mdi_Encode = jpeg_encode;
    s->iface.mdi_Metadata = jpeg_metadata;
    s->iface.mdi_Abort = jpeg_abort;
    s->iface.mdi_Close = jpeg_close;
    return &s->iface;
}

VOID
JpegFreeDecoder(struct MTDecoderIface *iface)
{
    struct JpegSession *s;

    if (iface == NULL) {
        return;
    }
    s = (struct JpegSession *)iface->mdi_Session;
    if (s != NULL) {
        /*
         * Publish on the submitter task (RELEASEDECODER).  SetMTMetadata
         * uses BOOPSI; never do that from an async worker.
         */
        jpeg_publish_metadata(s);
        jpeg_close_i(s);
        jpeg_pending_dispose(s);
        FreeVec(s);
    }
}
