/*
 * webp_decode.c - libwebp incremental decoder for webp.mediatype (V51).
 *
 * Engine from AWebGo AWebWebpAPL/webpsource.c (WebPIDecode / WebPIAppend /
 * WebPIDecGetRGB).  I/O uses PeekMTSource / ConsumeMTSource / WaitMTSource.
 * Writes Fast RGB24 (opaque) or RGBA32 (alpha) into MTImage.
 *
 * Calling conventions:
 *   mdi_* vectors → __STDARGS__ __SAVE_DS__
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <libraries/mediatypes.h>
#include <libraries/mtdecoder.h>
#include <libraries/mtimage.h>
#include <libraries/mtsource.h>
#include <libraries/metadataclass.h>
#include <proto/mediatypes.h>
#include <mediatypes/compiler.h>

#include <mediatypes/mt_amiga.h>
#include "webp/decode.h"
#include "webp_class.h"

struct WebpSession
{
    struct MTDecoderIface   iface;
    struct MTSource        *source;
    struct MTImage         *image;

    WebPIDecoder           *idec;
    WebPDecoderConfig       config;
    UBYTE                  *rgba;
    ULONG                   rgba_size;
    LONG                    stride;
    ULONG                   width;
    ULONG                   height;
    LONG                    has_alpha;
    LONG                    last_row;       /* last written row index (-1 none) */
    LONG                    header_done;
    LONG                    decoded;
    LONG                    aborted;
    LONG                    idec_ready;
    ULONG                   nat_width;      /* bitstream size before scaling */
    ULONG                   nat_height;

    /* Bytes already consumed from MTSource and fed (or pending feed) to idec. */
    UBYTE                  *feed;
    ULONG                   feed_len;
    ULONG                   feed_cap;
};

extern struct ExecBase *SysBase;

static LONG __STDARGS__ __SAVE_DS__ webp_header(APTR session);
static LONG __STDARGS__ __SAVE_DS__ webp_decode(APTR session,
    struct MTDecodeRequest *req);
static VOID __STDARGS__ __SAVE_DS__ webp_abort(APTR session);
static VOID __STDARGS__ __SAVE_DS__ webp_close(APTR session);

static LONG webp_header_i(struct WebpSession *s);
static LONG webp_prepare_output(struct WebpSession *s, struct MTDecodeRequest *req);
static LONG webp_decode_i(struct WebpSession *s, struct MTDecodeRequest *req);
static void webp_close_i(struct WebpSession *s);
static LONG webp_pull(struct WebpSession *s, ULONG want_more);
static LONG webp_ensure_feed(struct WebpSession *s, ULONG need);
static LONG webp_append_new(struct WebpSession *s, APTR data, ULONG len,
    VP8StatusCode *out_st);
static LONG webp_flush_rows(struct WebpSession *s);

/*
 * Grow the feed buffer and append `len` bytes from `src`.
 * Used both for the features pre-scan and for staging before idec exists.
 */
static LONG
webp_ensure_feed(struct WebpSession *s, ULONG need)
{
    UBYTE *nbuf;
    ULONG ncap;

    if (s == NULL) {
        return FALSE;
    }
    if (need <= s->feed_cap) {
        return TRUE;
    }
    ncap = s->feed_cap != 0 ? s->feed_cap : 8192UL;
    while (ncap < need) {
        if (ncap > 0x40000000UL) {
            return FALSE;
        }
        ncap *= 2;
    }
    nbuf = (UBYTE *)AllocVec(ncap, MEMF_PUBLIC);
    if (nbuf == NULL) {
        return FALSE;
    }
    if (s->feed_len > 0 && s->feed != NULL) {
        CopyMem(s->feed, nbuf, s->feed_len);
    }
    if (s->feed != NULL) {
        FreeVec(s->feed);
    }
    s->feed = nbuf;
    s->feed_cap = ncap;
    return TRUE;
}

/*
 * Pull at least `want_more` additional bytes into the feed buffer from
 * MTSource (Peek / Wait / Consume).  Returns TRUE if any bytes were added,
 * FALSE on EOF/abort/error with no progress when want_more > 0.
 */
static LONG
webp_pull(struct WebpSession *s, ULONG want_more)
{
    ULONG avail;
    APTR win;
    ULONG got;
    ULONG need;
    LONG wrc;
    ULONG before;

    if (s == NULL || s->source == NULL || s->aborted) {
        return FALSE;
    }
    before = s->feed_len;
    need = want_more != 0 ? want_more : 1UL;

    while (s->feed_len - before < need) {
        avail = 0;
        win = PeekMTSource(s->source, &avail);
        if (win == NULL || avail == 0) {
            wrc = WaitMTSource(s->source, 1, 0);
            if (wrc <= 0) {
                break;
            }
            avail = 0;
            win = PeekMTSource(s->source, &avail);
            if (win == NULL || avail == 0) {
                break;
            }
        }
        got = avail;
        if (!webp_ensure_feed(s, s->feed_len + got)) {
            return FALSE;
        }
        CopyMem(win, s->feed + s->feed_len, got);
        ConsumeMTSource(s->source, got);
        s->feed_len += got;

        /* Hard cap against garbage that is not a WebP file. */
        if (s->feed_len > 16UL * 1024UL * 1024UL) {
            return FALSE;
        }
    }
    return (s->feed_len > before) ? TRUE : FALSE;
}

static LONG
webp_append_new(struct WebpSession *s, APTR data, ULONG len,
    VP8StatusCode *out_st)
{
    VP8StatusCode st;

    if (s == NULL || s->idec == NULL) {
        return MTERROR_BAD_HANDLE;
    }
    if (data == NULL || len == 0) {
        st = WebPIAppend(s->idec, NULL, 0);
    } else {
        st = WebPIAppend(s->idec, (const uint8_t *)data, (size_t)len);
    }
    if (out_st != NULL) {
        *out_st = st;
    }
    if (st != VP8_STATUS_OK && st != VP8_STATUS_SUSPENDED) {
        return MTERROR_INVALID_DATA;
    }
    return MTERROR_OK;
}

/*
 * Publish newly decoded rows [last_row+1 .. last_y) into MTImage.
 * WebPIDecGetRGB last_y is a count: rows [0, last_y) are valid.
 */
static LONG
webp_flush_rows(struct WebpSession *s)
{
    int last_y;
    int out_w;
    int out_h;
    int out_stride;
    uint8_t *rgb;
    LONG y0;
    LONG y1;
    LONG y;
    ULONG bpr;
    UBYTE *row;

    if (s == NULL || s->idec == NULL || s->image == NULL || s->rgba == NULL) {
        return MTERROR_BAD_HANDLE;
    }

    last_y = 0;
    out_w = 0;
    out_h = 0;
    out_stride = 0;
    rgb = WebPIDecGetRGB(s->idec, &last_y, &out_w, &out_h, &out_stride);
    if (rgb == NULL || last_y <= 0) {
        return MTERROR_OK;
    }
    if (last_y > (int)s->height) {
        last_y = (int)s->height;
    }

    y0 = s->last_row + 1;
    y1 = (LONG)last_y - 1;
    if (y1 < y0) {
        return MTERROR_OK;
    }

    bpr = s->has_alpha ? (s->width * 4UL) : (s->width * 3UL);
    for (y = y0; y <= y1; y++) {
        row = s->rgba + (ULONG)y * (ULONG)s->stride;
        if (WriteMTImageRowsA(s->image, (ULONG)y, (ULONG)y + 1UL, row, bpr)
            != MTERROR_OK) {
            return MTERROR_NO_MEMORY;
        }
    }
    s->last_row = y1;
    return MTERROR_OK;
}

static LONG
webp_header_i(struct WebpSession *s)
{
    WebPBitstreamFeatures feat;
    VP8StatusCode st;
    ULONG fmt;
    LONG rc;

    if (s == NULL || s->source == NULL || s->image == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    if (s->header_done) {
        return MTERROR_OK;
    }
    if (MediaTypesBase == NULL) {
        return MTERROR_NOT_AVAILABLE;
    }

    MT_Clear(&feat, sizeof(feat));

    /* Accumulate until WebPGetFeatures can see the RIFF + VP8(X/L) header. */
    for (;;) {
        if (s->aborted) {
            return MTERROR_ABORTED;
        }
        if (s->feed_len > 0) {
            st = WebPGetFeatures(s->feed, (size_t)s->feed_len, &feat);
            if (st == VP8_STATUS_OK) {
                break;
            }
            if (st != VP8_STATUS_NOT_ENOUGH_DATA) {
                return MTERROR_INVALID_DATA;
            }
        }
        if (s->feed_len > 65536UL) {
            return MTERROR_INVALID_DATA;
        }
        if (!webp_pull(s, 1)) {
            return MTERROR_NOT_ENOUGH_DATA;
        }
    }

    if (feat.width <= 0 || feat.height <= 0 ||
        feat.width > 32767 || feat.height > 32767) {
        return MTERROR_INVALID_DATA;
    }

    /* Natural size from the bitstream.  Raster alloc + idec wait for Decode
     * so mdr_OutWidth/Height can enable libwebp use_scaling. */
    s->nat_width = (ULONG)feat.width;
    s->nat_height = (ULONG)feat.height;
    s->width = s->nat_width;
    s->height = s->nat_height;
    s->has_alpha = feat.has_alpha ? TRUE : FALSE;

    if (s->has_alpha) {
        fmt = MTPF_RGBA32;
    } else {
        fmt = MTPF_RGB24;
    }

    rc = SetMTImageGeometryA(s->image, s->width, s->height, fmt);
    if (rc != MTERROR_OK) {
        return rc;
    }

    s->last_row = -1;
    s->header_done = TRUE;
    return MTERROR_OK;
}

static LONG
webp_prepare_output(struct WebpSession *s, struct MTDecodeRequest *req)
{
    ULONG out_w;
    ULONG out_h;
    ULONG fmt;
    LONG rc;

    if (s == NULL || s->image == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    if (s->idec_ready) {
        return MTERROR_OK;
    }

    out_w = s->nat_width > 0 ? s->nat_width : s->width;
    out_h = s->nat_height > 0 ? s->nat_height : s->height;
    /* Same aspect gate as JPEG: non-uniform Out stretches via use_scaling. */
    if (req != NULL && req->mdr_OutWidth > 0 && req->mdr_OutHeight > 0 &&
        req->mdr_OutWidth < out_w && req->mdr_OutHeight < out_h &&
        out_w > 0 && out_h > 0) {
        ULONG a = (ULONG)req->mdr_OutWidth * out_h;
        ULONG b = (ULONG)req->mdr_OutHeight * out_w;
        ULONG diff = (a > b) ? (a - b) : (b - a);
        ULONG larger = (a > b) ? a : b;
        if (larger > 0 && diff * 8UL <= larger) {
            out_w = req->mdr_OutWidth;
            out_h = req->mdr_OutHeight;
            if (out_w < 1) out_w = 1;
            if (out_h < 1) out_h = 1;
        }
    }

    s->width = out_w;
    s->height = out_h;
    if (s->has_alpha) {
        fmt = MTPF_RGBA32;
        s->stride = (LONG)((s->width * 4UL + 3UL) & ~3UL);
    } else {
        fmt = MTPF_RGB24;
        s->stride = (LONG)((s->width * 3UL + 3UL) & ~3UL);
    }

    rc = SetMTImageGeometryA(s->image, s->width, s->height, fmt);
    if (rc != MTERROR_OK) {
        return rc;
    }

    s->rgba_size = (ULONG)s->stride * s->height;
    s->rgba = (UBYTE *)AllocVec(s->rgba_size, MEMF_PUBLIC | MEMF_CLEAR);
    if (s->rgba == NULL) {
        return MTERROR_NO_MEMORY;
    }

    if (!WebPInitDecoderConfig(&s->config)) {
        return MTERROR_NOT_AVAILABLE;
    }
    s->config.options.bypass_filtering = 1;
    s->config.options.no_fancy_upsampling = 1;
    if (req != NULL && req->mdr_OutWidth > 0 && req->mdr_OutHeight > 0 &&
        (out_w < s->nat_width || out_h < s->nat_height)) {
        s->config.options.use_scaling = 1;
        s->config.options.scaled_width = (int)out_w;
        s->config.options.scaled_height = (int)out_h;
    }
    s->config.output.colorspace = s->has_alpha ? MODE_RGBA : MODE_RGB;
    s->config.output.width = (int)s->width;
    s->config.output.height = (int)s->height;
    s->config.output.is_external_memory = 1;
    s->config.output.u.RGBA.rgba = s->rgba;
    s->config.output.u.RGBA.stride = (int)s->stride;
    s->config.output.u.RGBA.size = (size_t)s->rgba_size;

    s->idec = WebPIDecode(NULL, 0, &s->config);
    if (s->idec == NULL) {
        return MTERROR_NO_MEMORY;
    }
    s->idec_ready = TRUE;
    s->last_row = -1;
    return MTERROR_OK;
}

static LONG
webp_decode_i(struct WebpSession *s, struct MTDecodeRequest *req)
{
    LONG rc;
    VP8StatusCode st;
    ULONG avail;
    APTR win;
    LONG wrc;
    LONG done;

    if (s == NULL) {
        return MTERROR_PARAM_INVALID;
    }
    if (s->decoded) {
        return MTERROR_OK;
    }
    if (s->aborted) {
        return MTERROR_ABORTED;
    }

    if (!s->header_done) {
        rc = webp_header_i(s);
        if (rc != MTERROR_OK) {
            return rc;
        }
    }
    rc = webp_prepare_output(s, req);
    if (rc != MTERROR_OK) {
        return rc;
    }
    if (s->idec == NULL || !s->idec_ready) {
        return MTERROR_BAD_HANDLE;
    }

    /* First Append: everything already pulled during the features scan. */
    st = VP8_STATUS_SUSPENDED;
    if (s->feed_len > 0) {
        rc = webp_append_new(s, s->feed, s->feed_len, &st);
        if (rc != MTERROR_OK) {
            return rc;
        }
        /* Do not re-append these bytes. */
        s->feed_len = 0;
        rc = webp_flush_rows(s);
        if (rc != MTERROR_OK) {
            return rc;
        }
        if (st == VP8_STATUS_OK) {
            s->decoded = TRUE;
            return MTERROR_OK;
        }
    }

    done = FALSE;
    while (!done) {
        if (s->aborted) {
            return MTERROR_ABORTED;
        }

        avail = 0;
        win = PeekMTSource(s->source, &avail);
        if (win == NULL || avail == 0) {
            wrc = WaitMTSource(s->source, 1, 0);
            if (wrc <= 0) {
                /* EOF — flush empty append so libwebp finalizes. */
                rc = webp_append_new(s, NULL, 0, &st);
                if (rc != MTERROR_OK) {
                    return rc;
                }
                done = TRUE;
            } else {
                continue;
            }
        } else {
            rc = webp_append_new(s, win, avail, &st);
            if (rc != MTERROR_OK) {
                return rc;
            }
            ConsumeMTSource(s->source, avail);
        }

        rc = webp_flush_rows(s);
        if (rc != MTERROR_OK) {
            return rc;
        }

        if (st == VP8_STATUS_OK) {
            done = TRUE;
        }
    }

    /* Ensure every row is published if the last band was partial. */
    if (s->last_row < (LONG)s->height - 1) {
        rc = webp_flush_rows(s);
        if (rc != MTERROR_OK) {
            return rc;
        }
    }

    s->decoded = TRUE;
    return MTERROR_OK;
}

static void
webp_close_i(struct WebpSession *s)
{
    if (s == NULL) {
        return;
    }
    if (s->idec != NULL) {
        WebPIDelete(s->idec);
        s->idec = NULL;
    }
    s->idec_ready = FALSE;
    if (s->rgba != NULL) {
        FreeVec(s->rgba);
        s->rgba = NULL;
    }
    if (s->feed != NULL) {
        FreeVec(s->feed);
        s->feed = NULL;
    }
    s->feed_len = 0;
    s->feed_cap = 0;
    /* External rgba is owned by us (is_external_memory); do not
     * WebPFreeDecBuffer — that path is for libwebp-owned private_memory. */
}

static LONG __STDARGS__ __SAVE_DS__
webp_header(APTR session)
{
    return webp_header_i((struct WebpSession *)session);
}

static LONG __STDARGS__ __SAVE_DS__
webp_decode(APTR session, struct MTDecodeRequest *req)
{
    return webp_decode_i((struct WebpSession *)session, req);
}

static VOID __STDARGS__ __SAVE_DS__
webp_abort(APTR session)
{
    struct WebpSession *s;

    s = (struct WebpSession *)session;
    if (s != NULL) {
        s->aborted = TRUE;
    }
}

static VOID __STDARGS__ __SAVE_DS__
webp_close(APTR session)
{
    webp_close_i((struct WebpSession *)session);
}

struct MTDecoderIface *
WebpCreateDecoder(struct MTSource *src, struct MTImage *img)
{
    struct WebpSession *s;

    s = (struct WebpSession *)AllocVec(sizeof(struct WebpSession),
        MEMF_PUBLIC | MEMF_CLEAR);
    if (s == NULL) {
        return NULL;
    }
    s->source = src;
    s->image = img;
    s->last_row = -1;
    s->iface.mdi_Version = MTDI_VERSION;
    s->iface.mdi_Session = s;
    s->iface.mdi_Source = src;
    s->iface.mdi_Image = img;
    s->iface.mdi_Header = webp_header;
    s->iface.mdi_Decode = webp_decode;
    s->iface.mdi_Encode = NULL;
    s->iface.mdi_Metadata = NULL;
    s->iface.mdi_Abort = webp_abort;
    s->iface.mdi_Close = webp_close;
    return &s->iface;
}

VOID
WebpFreeDecoder(struct MTDecoderIface *iface)
{
    struct WebpSession *s;

    if (iface == NULL) {
        return;
    }
    s = (struct WebpSession *)iface->mdi_Session;
    if (s != NULL) {
        webp_close_i(s);
        FreeVec(s);
    }
}
